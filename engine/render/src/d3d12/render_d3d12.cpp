#include <engine_render/render.h>
#include <engine_render/render_formats.h>
#include <engine_render/render_math.h>

#include <engine_core/assert.h>
#include <engine_core/log.h>
#include <engine_core/types.h>
#include <engine_core/algorithm.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>

#include <dxgi1_6.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <d3dcompiler.h>

#if defined(_DEBUG)
#include <dxgidebug.h>
#endif

namespace ENGINE {

	namespace {

		/// Constants 
		static constexpr u32 kMaxFramesInFlight = 3;
		static constexpr u64 kFrameCBCapacity = 1024 * 1024; // 1 MB
		static constexpr u32 kMaxBuffers = 1024;
		static constexpr u32 kMaxShaders = 1024;
		static constexpr u32 kMaxPipelines = 1024;
		static constexpr u32 kMaxMeshes = 1024;
		static constexpr u32 kMaxDrawItems = 1024;
		static constexpr UINT kCBSize = 256;

		/// DX12 error handling
		static const char* HrToString(HRESULT hr) {
			switch(hr) {
				case S_OK: return "S_OK";
				case S_FALSE: return "S_FALSE";
				case E_FAIL: return "E_FAIL";
				case E_INVALIDARG: return "E_INVALIDARG";
				case E_OUTOFMEMORY: return "E_OUTOFMEMORY";
				case E_NOTIMPL: return "E_NOTIMPL";
				case E_NOINTERFACE: return "E_NOINTERFACE";
				case DXGI_ERROR_DEVICE_REMOVED: return "DXGI_ERROR_DEVICE_REMOVED";
				case DXGI_ERROR_DEVICE_HUNG: return "DXGI_ERROR_DEVICE_HUNG";
				case DXGI_ERROR_DEVICE_RESET: return "DXGI_ERROR_DEVICE_RESET";
				case DXGI_ERROR_DRIVER_INTERNAL_ERROR: return "DXGI_ERROR_DRIVER_INTERNAL_ERROR";
				case DXGI_ERROR_INVALID_CALL: return "DXGI_ERROR_INVALID_CALL";
				case DXGI_ERROR_NOT_FOUND: return "DXGI_ERROR_NOT_FOUND";
				case DXGI_ERROR_UNSUPPORTED: return "DXGI_ERROR_UNSUPPORTED";
				case DXGI_ERROR_WAS_STILL_DRAWING: return "DXGI_ERROR_WAS_STILL_DRAWING";
				default: return "UNKNOWN_HRESULT";
			}
		}

#define DX12_LOG_FAILURE(expr_, hr_) \
    ENGINE_LOG_ERROR( \
        "[Render/D3D12] %s failed at %s:%d (hr=0x%08X, %s)", \
        (expr_), __FILE__, __LINE__, (u32)(hr_), HrToString((hr_)))

#define DX12_TRY(expr_) \
    do { \
        const HRESULT _hr_ = (expr_); \
        if(FAILED(_hr_)) { \
            DX12_LOG_FAILURE(#expr_, _hr_); \
            return false; \
        } \
    } while(0)

#define DX12_CHECK(expr_) \
    do { \
        const HRESULT _hr_ = (expr_); \
        if(FAILED(_hr_)) { \
            DX12_LOG_FAILURE(#expr_, _hr_); \
            ENGINE_ASSERT(false && "DX12_CHECK failed"); \
        } \
    } while(0)

		/// Helpers

		template<typename T>
		static void SafeRelease(T*& obj) {
			if(obj) {
				obj->Release();
				obj = nullptr;
			}
		}

		static inline HWND ToHWND(void* h) {
			return static_cast<HWND>(h);
		}

		static bool Utf8ToWide(const char* src, wchar_t* dst, u32 dstCount) {
			if(!src || !dst || dstCount == 0)
				return false;

			const int written = MultiByteToWideChar(
				CP_UTF8,
				0,
				src,
				-1,
				dst,
				static_cast<int>(dstCount));

			return written > 0;
		}

		static bool EnableDebugLayer() {
#if defined (_DEBUG)
			ID3D12Debug* debug = nullptr;
			if(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
				debug->EnableDebugLayer();
				debug->Release();
				return true;
			}
#endif
			return false;
		}

		static void SetDebugName(ID3D12Object* obj, const char* name) {
			if(!obj || !name || name[0] == '\0')
				return;

			wchar_t wideName[256] = {};
			if(Utf8ToWide(name, wideName, _countof(wideName)))
				obj->SetName(wideName);
		}

#if defined(NDEBUG)
	#define DX12_SET_DEBUG_NAME(obj, name) ((void)0)   
#else
	#define DX12_SET_DEBUG_NAME(obj, name) SetDebugName(obj, name)
#endif

		/// Structs
		struct ResourceSlot {
			bool alive = false;
			u16 generation = 1;
		};

		struct MeshResource {
			ResourceSlot slot = {};

			BufferHandle vertexBuffer = {};
			BufferHandle indexBuffer = {};

			u32 vertexCount = 0;
			u32 indexCount = 0;
			u32 vertexStride = 0;

			IndexFormat indexFormat = IndexFormat::Unknown;
			PrimitiveTopology topology = PrimitiveTopology::TriangleList;

			VertexLayoutDesc vertexLayout = {};
		};

		struct ShaderResource {
			ResourceSlot slot = {};
			ShaderStage stage = ShaderStage::Unknown;
			ID3DBlob* bytecode = nullptr;
		};

		struct PipelineResource {
			ResourceSlot slot = {};
			PrimitiveTopology topology = PrimitiveTopology::Unknown;
			ID3D12RootSignature* rootSig = nullptr;
			ID3D12PipelineState* pso = nullptr;
		};

		struct BufferResource {
			ResourceSlot slot = {};
			
			BufferUsage usage = BufferUsage::Unknown;
			CPUAccessMode cpuAccess = CPUAccessMode::None;
			BufferMemoryMode memoryMode = BufferMemoryMode::Auto;

			u64 size = 0;
			u64 allocSize = 0;

			ID3D12Resource* resource = nullptr;
			void* mapped = nullptr;
			D3D12_GPU_VIRTUAL_ADDRESS gpuAddress = 0;
		};

		struct FrameContext {
			ID3D12CommandAllocator* cmdAllocator = nullptr;
			ID3D12Resource* backBuffer = nullptr;
			u64 fenceValue = 0;
		};

		struct RendererState {
			bool initialized = false;

			void* windowHandle = nullptr;

			u32 width = 0;
			u32 height = 0;
			u32 backBufferCount = 0;
			u32 frameIndex = 0;

			bool debugEnabled = false;
			bool vsync = true;
			bool allowTearingRequested = false;
			bool allowTearingSupported = false;
			bool allowTearingEnabled = false;

			IDXGIFactory6* factory = nullptr;
			IDXGIAdapter1* adapter = nullptr;
			ID3D12Device* device = nullptr;
			ID3D12CommandQueue* cmdQueue = nullptr;
			IDXGISwapChain3* swapchain = nullptr;
			ID3D12GraphicsCommandList* cmdList = nullptr;

			ID3D12DescriptorHeap* rtvHeap = nullptr;
			u32 rtvDescriptorSize = 0;

			ID3D12DescriptorHeap* dsvHeap = nullptr;
			ID3D12Resource* depthBuffer = nullptr;
			DXGI_FORMAT depthFormat = DXGI_FORMAT_D32_FLOAT;

			ID3D12Fence* frameFence = nullptr;
			HANDLE fenceEvent = nullptr;
			u64 nextFenceValue = 1;

			D3D12_VIEWPORT viewport = {};
			D3D12_RECT scissorRect = {};

			FrameContext frames[kMaxFramesInFlight] = {};

			BufferHandle frameCB = {};
			u64 frameCBCapacity = 0;
			u64 frameCBOffset = 0;
			BufferResource buffers[kMaxBuffers] = {};

			ShaderResource shaders[kMaxShaders] = {};
			PipelineResource pipelines[kMaxPipelines] = {};

			MeshResource meshes[kMaxMeshes] = {};

			DrawItem drawItems[kMaxDrawItems];
			u32 drawItemCount = 0;
		};

		static RendererState g_render = {};

		/// Shader Helpers

		static ShaderResource* GetShaderResource(ShaderHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Shader))
				return nullptr;

			const u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxShaders)
				return nullptr;

			ShaderResource& s = g_render.shaders[index];

			if(!s.slot.alive)
				return nullptr;

			if(s.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &s;
		}

		static ID3DBlob* GetShaderBytecode(ShaderHandle handle) {
			ShaderResource* s = GetShaderResource(handle);
			ENGINE_ASSERT(s);
			ENGINE_ASSERT(s->bytecode);
			return s->bytecode;
		}

		static ShaderStage GetShaderStage(ShaderHandle handle) {
			ShaderResource* s = GetShaderResource(handle);
			ENGINE_ASSERT(s);
			return s->stage;
		}

		static ShaderHandle AllocShaderHandle(RenderHandleSubType type) {
			for(u32 i = 1; i < kMaxShaders; ++i) {
				ShaderResource& s = g_render.shaders[i];

				if(!s.slot.alive) {
					const u16 gen = s.slot.generation ? s.slot.generation : 1;
					s = {};
					s.slot.alive = true;
					s.slot.generation = gen;
					return ShaderHandle{ MakeRenderHandleValue(RenderHandleType::Shader, type, s.slot.generation, i) };
				}
			}
			return {};
		}

		static ShaderHandle AllocVertexShaderHandle() {
			return AllocShaderHandle(RenderHandleSubType::VertexShader);
		}
		static ShaderHandle AllocPixelShaderHandle() {
			return AllocShaderHandle(RenderHandleSubType::PixelShader);
		}
		static ShaderHandle AllocGeometryShaderHandle() {
			return AllocShaderHandle(RenderHandleSubType::GeometryShader);
		}
		static ShaderHandle AllocHullShaderHandle() {
			return AllocShaderHandle(RenderHandleSubType::HullShader);
		}
		static ShaderHandle AllocDomainShaderHandle() {
			return AllocShaderHandle(RenderHandleSubType::DomainShader);
		}
		static ShaderHandle AllocComputeShaderHandle() {
			return AllocShaderHandle(RenderHandleSubType::ComputeShader);
		}

		static const char* ShaderStageToProfile(ShaderStage stage) {
			switch(stage) {
				case ShaderStage::Vertex:   return "vs_5_0";
				case ShaderStage::Pixel:    return "ps_5_0";
				case ShaderStage::Geometry: return "gs_5_0";
				case ShaderStage::Hull:     return "hs_5_0";
				case ShaderStage::Domain:   return "ds_5_0";
				case ShaderStage::Compute:  return "cs_5_0";
				default:                    return nullptr;
			}
		}

		static bool CompileShaderFromFile(const wchar_t* path, const char* entry, const char* target, ID3DBlob** outBlob) {
			ENGINE_ASSERT(path);
			ENGINE_ASSERT(entry);
			ENGINE_ASSERT(target);
			ENGINE_ASSERT(outBlob);

			*outBlob = nullptr;

			UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
			flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

			ID3DBlob* shaderBlob = nullptr;
			ID3DBlob* errorBlob = nullptr;

			const HRESULT hr = D3DCompileFromFile(
				path,
				nullptr,
				D3D_COMPILE_STANDARD_FILE_INCLUDE,
				entry,
				target,
				flags,
				0,
				&shaderBlob,
				&errorBlob);

			if(FAILED(hr)) {
				if(errorBlob) {
					const char* msg = static_cast<const char*>(errorBlob->GetBufferPointer());
					ENGINE_LOG_ERROR("[Render/D3D12] Shader compile failed: %s", msg ? msg : "<no message>");
				}
				else {
					DX12_LOG_FAILURE("D3DCompileFromFile", hr);
				}

				SafeRelease(shaderBlob);
				SafeRelease(errorBlob);
			}

			SafeRelease(errorBlob);
			*outBlob = shaderBlob;
			return true;
		}

		static bool CompileShaderFromDesc(const ShaderDesc& desc, ID3DBlob** outBlob) {
			ENGINE_ASSERT(outBlob);
			*outBlob = nullptr;

			if(!desc.path || !desc.entry) {
				ENGINE_LOG_ERROR("[Render/D3D12] CompileShaderFromDesc failed: missing path or entry");
				return false;
			}

			const char* target = ShaderStageToProfile(desc.stage);
			if(!target) {
				ENGINE_LOG_ERROR("[Render/D3D12] CompileShaderFromDesc failed: unsupported shader stage");
				return false;
			}

			wchar_t widePath[512] = {};
			if(!Utf8ToWide(desc.path, widePath, _countof(widePath))) {
				ENGINE_LOG_ERROR("[Render/D3D12] Failed to convert shader path to wide string: %s", desc.path);
				return false;
			}

			UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
			if(g_render.debugEnabled)
				flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

			ID3DBlob* shaderBlob = nullptr;
			ID3DBlob* errorBlob = nullptr;

			const HRESULT hr = D3DCompileFromFile(
				widePath,
				nullptr,
				D3D_COMPILE_STANDARD_FILE_INCLUDE,
				desc.entry,
				target,
				flags,
				0,
				&shaderBlob,
				&errorBlob);

			if(FAILED(hr)) {
				if(errorBlob) {
					const char* msg = static_cast<const char*>(errorBlob->GetBufferPointer());
					ENGINE_LOG_ERROR("[Render/D3D12] Shader compile failed (%s): %s",
						desc.path, msg ? msg : "<no message>");
				}
				else {
					DX12_LOG_FAILURE("D3DCompileFromFile", hr);
				}

				SafeRelease(shaderBlob);
				SafeRelease(errorBlob);
				return false;
			}

			SafeRelease(errorBlob);
			*outBlob = shaderBlob;
			return true;
		}

		static void DestroyShaderResource(ShaderResource& s) {
			u16 nextGen = s.slot.generation + 1;
			if(nextGen == 0)
				nextGen = 1;

			SafeRelease(s.bytecode);
			s = {};
			s.slot.generation = nextGen;
		}

		static void DestroyAllShaders() {
			for(u32 i = 1; i < kMaxShaders; ++i) {
				if(g_render.shaders[i].slot.alive)
					DestroyShaderResource(g_render.shaders[i]);
			}
		}

		/// Pipeline Helpers

		static PipelineResource* GetPipelineResource(PipelineHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Pipeline))
				return nullptr;

			const u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxPipelines)
				return nullptr;

			PipelineResource& p = g_render.pipelines[index];

			if(!p.slot.alive)
				return nullptr;

			if(p.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &p;
		}

		static PipelineHandle AllocPipelineHandle() {
			for(u32 i = 1; i < kMaxPipelines; ++i) {
				PipelineResource& p = g_render.pipelines[i];

				if(!p.slot.alive) {
					const u16 gen = p.slot.generation ? p.slot.generation : 1;
					p = {};
					p.slot.alive = true;
					p.slot.generation = gen;
					return PipelineHandle{ MakeRenderHandleValue(RenderHandleType::Pipeline, RenderHandleSubType::None, p.slot.generation, i) };
				}
			}
			return {};
		}

		static void DestroyPipelineResource(PipelineResource& p) {
			u16 nextGen = p.slot.generation + 1;
			if(nextGen == 0)
				nextGen = 1;

			SafeRelease(p.pso);
			SafeRelease(p.rootSig);
			p = {};
			p.slot.generation = nextGen;
		}

		static void DestroyAllPipelines() {
			for(u32 i = 1; i < kMaxPipelines; ++i) {
				if(g_render.pipelines[i].slot.alive)
					DestroyPipelineResource(g_render.pipelines[i]);
			}
		}

		static DXGI_FORMAT ToDXGIFormat(TextureFormat fmt) {
			switch(fmt) {
				case TextureFormat::RGBA8_UNORM:       return DXGI_FORMAT_R8G8B8A8_UNORM;
				case TextureFormat::BGRA8_UNORM:       return DXGI_FORMAT_B8G8R8A8_UNORM;
				case TextureFormat::RGBA16_FLOAT:      return DXGI_FORMAT_R16G16B16A16_FLOAT;
				case TextureFormat::D24_UNORM_S8_UINT: return DXGI_FORMAT_D24_UNORM_S8_UINT;
				case TextureFormat::D32_FLOAT:         return DXGI_FORMAT_D32_FLOAT;
				default:                               return DXGI_FORMAT_UNKNOWN;
			}
		}

		static D3D12_PRIMITIVE_TOPOLOGY_TYPE ToD3D12PrimitiveTopologyType(PrimitiveTopology t) {
			switch(t) {
				case PrimitiveTopology::TriangleList:
				case PrimitiveTopology::TriangleStrip:
					return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;

				case PrimitiveTopology::LineList:
				case PrimitiveTopology::LineStrip:
					return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;

				default:
					return D3D12_PRIMITIVE_TOPOLOGY_TYPE_UNDEFINED;
			}
		}

		static D3D_PRIMITIVE_TOPOLOGY ToD3DPrimitiveTopology(PrimitiveTopology t) {
			switch(t) {
				case PrimitiveTopology::TriangleList:  return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
				case PrimitiveTopology::TriangleStrip: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
				case PrimitiveTopology::LineList:      return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
				case PrimitiveTopology::LineStrip:     return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
				default:                               return D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
			}
		}

		static D3D12_FILL_MODE ToD3D12FillMode(FillMode mode) {
			switch(mode) {
				case FillMode::Wireframe: return D3D12_FILL_MODE_WIREFRAME;
				case FillMode::Solid:
				default:                  return D3D12_FILL_MODE_SOLID;
			}
		}

		static D3D12_CULL_MODE ToD3D12CullMode(CullMode mode) {
			switch(mode) {
				case CullMode::None:  return D3D12_CULL_MODE_NONE;
				case CullMode::Front: return D3D12_CULL_MODE_FRONT;
				case CullMode::Back:
				default:              return D3D12_CULL_MODE_BACK;
			}
		}

		static D3D12_STENCIL_OP ToD3D12StencilOp(StencilOp op) {
			switch(op) {
				case StencilOp::Keep:           return D3D12_STENCIL_OP_KEEP;
				case StencilOp::Zero:           return D3D12_STENCIL_OP_ZERO;
				case StencilOp::Replace:        return D3D12_STENCIL_OP_REPLACE;
				case StencilOp::IncrementClamp: return D3D12_STENCIL_OP_INCR_SAT;
				case StencilOp::DecrementClamp: return D3D12_STENCIL_OP_DECR_SAT;
				case StencilOp::Invert:         return D3D12_STENCIL_OP_INVERT;
				case StencilOp::IncrementWrap:  return D3D12_STENCIL_OP_INCR;
				case StencilOp::DecrementWrap:  return D3D12_STENCIL_OP_DECR;
				default:                        return D3D12_STENCIL_OP_KEEP;
			}
		}

		static D3D12_BLEND ToD3D12Blend(BlendFactor factor) {
			switch(factor) {
				case BlendFactor::Zero:        return D3D12_BLEND_ZERO;
				case BlendFactor::One:         return D3D12_BLEND_ONE;
				case BlendFactor::SrcColor:    return D3D12_BLEND_SRC_COLOR;
				case BlendFactor::InvSrcColor: return D3D12_BLEND_INV_SRC_COLOR;
				case BlendFactor::SrcAlpha:    return D3D12_BLEND_SRC_ALPHA;
				case BlendFactor::InvSrcAlpha: return D3D12_BLEND_INV_SRC_ALPHA;
				case BlendFactor::DstColor:    return D3D12_BLEND_DEST_COLOR;
				case BlendFactor::InvDstColor: return D3D12_BLEND_INV_DEST_COLOR;
				case BlendFactor::DstAlpha:    return D3D12_BLEND_DEST_ALPHA;
				case BlendFactor::InvDstAlpha: return D3D12_BLEND_INV_DEST_ALPHA;
				default:                       return D3D12_BLEND_ONE;
			}
		}

		static D3D12_BLEND_OP ToD3D12BlendOp(BlendOp op) {
			switch(op) {
				case BlendOp::Add:             return D3D12_BLEND_OP_ADD;
				case BlendOp::Subtract:        return D3D12_BLEND_OP_SUBTRACT;
				case BlendOp::ReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
				case BlendOp::Min:             return D3D12_BLEND_OP_MIN;
				case BlendOp::Max:             return D3D12_BLEND_OP_MAX;
				default:                       return D3D12_BLEND_OP_ADD;
			}
		}

		static UINT8 ToD3D12ColorWriteMask(u8 mask) {
			UINT8 result = 0;

			if(mask & static_cast<u8>(ColorWriteMask::Red))
				result |= D3D12_COLOR_WRITE_ENABLE_RED;
			if(mask & static_cast<u8>(ColorWriteMask::Green))
				result |= D3D12_COLOR_WRITE_ENABLE_GREEN;
			if(mask & static_cast<u8>(ColorWriteMask::Blue))
				result |= D3D12_COLOR_WRITE_ENABLE_BLUE;
			if(mask & static_cast<u8>(ColorWriteMask::Alpha))
				result |= D3D12_COLOR_WRITE_ENABLE_ALPHA;

			return result;
		}

		static D3D12_COMPARISON_FUNC ToD3D12ComparisonFunc(CompareOp op) {
			switch(op) {
				case CompareOp::Never:        return D3D12_COMPARISON_FUNC_NEVER;
				case CompareOp::Less:         return D3D12_COMPARISON_FUNC_LESS;
				case CompareOp::Equal:        return D3D12_COMPARISON_FUNC_EQUAL;
				case CompareOp::LessEqual:    return D3D12_COMPARISON_FUNC_LESS_EQUAL;
				case CompareOp::Greater:      return D3D12_COMPARISON_FUNC_GREATER;
				case CompareOp::NotEqual:     return D3D12_COMPARISON_FUNC_NOT_EQUAL;
				case CompareOp::GreaterEqual: return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
				case CompareOp::Always:
				default:                      return D3D12_COMPARISON_FUNC_ALWAYS;
			}
		}

		/// InputLayout

		static const char* ToSemanticName(VertexSemantic semantic) {
			switch(semantic) {
				case VertexSemantic::Position:     return "POSITION";
				case VertexSemantic::Normal:       return "NORMAL";
				case VertexSemantic::Tangent:      return "TANGENT";
				case VertexSemantic::Bitangent:    return "BITANGENT";
				case VertexSemantic::Color:        return "COLOR";
				case VertexSemantic::TexCoord:     return "TEXCOORD";
				case VertexSemantic::JointIndices: return "BLENDINDICES";
				case VertexSemantic::JointWeights: return "BLENDWEIGHT";
				default:                           return nullptr;
			}
		}

		static DXGI_FORMAT ToDXGIFormat(VertexElementFormat fmt) {
			switch(fmt) {
				case VertexElementFormat::Float1:   return DXGI_FORMAT_R32_FLOAT;
				case VertexElementFormat::Float2:   return DXGI_FORMAT_R32G32_FLOAT;
				case VertexElementFormat::Float3:   return DXGI_FORMAT_R32G32B32_FLOAT;
				case VertexElementFormat::Float4:   return DXGI_FORMAT_R32G32B32A32_FLOAT;

				case VertexElementFormat::UInt8x4:  return DXGI_FORMAT_R8G8B8A8_UINT;
				case VertexElementFormat::UInt16x2: return DXGI_FORMAT_R16G16_UINT;
				case VertexElementFormat::UInt16x4: return DXGI_FORMAT_R16G16B16A16_UINT;
				case VertexElementFormat::UInt32x1: return DXGI_FORMAT_R32_UINT;
				case VertexElementFormat::UInt32x2: return DXGI_FORMAT_R32G32_UINT;
				case VertexElementFormat::UInt32x3: return DXGI_FORMAT_R32G32B32_UINT;
				case VertexElementFormat::UInt32x4: return DXGI_FORMAT_R32G32B32A32_UINT;

				default:                            return DXGI_FORMAT_UNKNOWN;
			}
		}

		static D3D12_INPUT_CLASSIFICATION ToD3D12InputClassification(VertexInputRate rate) {
			switch(rate) {
				case VertexInputRate::PerInstance:
					return D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA;
				case VertexInputRate::PerVertex:
				default:
					return D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
			}
		}

		struct InputLayoutBuildResult {
			D3D12_INPUT_ELEMENT_DESC elements[16] = {};
			u32 count = 0;
		};

		static InputLayoutBuildResult BuildInputLayout(const VertexLayoutDesc& layout) {
			InputLayoutBuildResult r = {};

			if(!layout.attributes || layout.attributeCount == 0)
				return r;

			ENGINE_ASSERT(layout.attributeCount <= 16);

			for(u32 i = 0; i < layout.attributeCount; ++i) {
				const VertexAttributeDesc& a = layout.attributes[i];

				const char* semanticName = ToSemanticName(a.semantic);
				const DXGI_FORMAT dxgiFormat = ToDXGIFormat(a.format);

				ENGINE_ASSERT(semanticName);
				ENGINE_ASSERT(dxgiFormat != DXGI_FORMAT_UNKNOWN);

				r.elements[i].SemanticName = semanticName;
				r.elements[i].SemanticIndex = a.semanticIndex;
				r.elements[i].Format = dxgiFormat;
				r.elements[i].InputSlot = a.inputSlot;
				r.elements[i].AlignedByteOffset = a.offset;
				r.elements[i].InputSlotClass = ToD3D12InputClassification(a.inputRate);
				r.elements[i].InstanceDataStepRate = (a.inputRate == VertexInputRate::PerInstance) ? 1 : 0;
			}

			r.count = layout.attributeCount;
			return r;
		}

		/// Buffer Helpers

		static u64 AlignUpU64(u64 value, u64 alignment) {
			return (value + (alignment - 1)) & ~(alignment - 1);
		}

		static BufferResource* GetBufferResource(BufferHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Buffer))
				return nullptr;

			const u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxBuffers)
				return nullptr;

			BufferResource& b = g_render.buffers[index];

			if(!b.slot.alive)
				return nullptr;

			if(b.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &b;
		}

		static D3D12_GPU_VIRTUAL_ADDRESS GetBufferGPUAddress(BufferHandle handle) {
			BufferResource* b = GetBufferResource(handle);
			ENGINE_ASSERT(b);
			ENGINE_ASSERT(b->resource);
			return b->gpuAddress;
		}

		static BufferHandle AllocBufferHandle(RenderHandleSubType type) {
			for(u32 i = 1; i < kMaxBuffers; ++i) {
				BufferResource& b = g_render.buffers[i];

				if(!b.slot.alive) {
					const u16 gen = b.slot.generation ? b.slot.generation : 1;

					b = {};
					b.slot.alive = true;
					b.slot.generation = gen;

					return BufferHandle{ MakeRenderHandleValue(RenderHandleType::Buffer, type, gen, i) };
				}
			}

			return {};
		}

		static void DestroyBufferResource(BufferResource& b) {
			u16 nextGen = b.slot.generation + 1;
			if(nextGen == 0) nextGen = 1;

			if(b.resource) {
				if(b.mapped) {
					b.resource->Unmap(0, nullptr);
					b.mapped = nullptr;
				}

				SafeRelease(b.resource);
			}

			b = {};
			b.slot.generation = nextGen;
		}

		static void DestroyAllBuffers() {
			for(u32 i = 1; i < kMaxBuffers; ++i) {
				if(g_render.buffers[i].slot.alive)
					DestroyBufferResource(g_render.buffers[i]);
			}
		}

		static bool CreateFrameConstantBuffer() {
			BufferDesc desc = MakeConstantBufferDesc(
				kFrameCBCapacity,
				nullptr,
				"FrameConstantBuffer");

			g_render.frameCB = Render_CreateBuffer(desc);
			if(g_render.frameCB.value == 0) {
				ENGINE_LOG_ERROR("[Render] Failed to create frame constant buffer");
				return false;
			}

			g_render.frameCBCapacity = kFrameCBCapacity;
			g_render.frameCBOffset = 0;
			return true;
		}

		static void DestroyFrameConstantBuffer() {
			Render_DestroyBuffer(g_render.frameCB);
			g_render.frameCB = {};
			g_render.frameCBCapacity = 0;
			g_render.frameCBOffset = 0;
		}
		  
		/// Mesh Helpers

		static MeshResource* GetMeshResource(MeshHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Mesh))
				return nullptr;

			const u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxMeshes)
				return nullptr;

			MeshResource& m = g_render.meshes[index];

			if(!m.slot.alive)
				return nullptr;

			if(m.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &m;
		}

		static MeshHandle AllocMeshHandle() {
			for(u32 i = 1; i < kMaxMeshes; ++i) {
				MeshResource& m = g_render.meshes[i];

				if(!m.slot.alive) {
					const u16 gen = m.slot.generation ? m.slot.generation : 1;
					m = {};
					m.slot.alive = true;
					m.slot.generation = gen;
					return MeshHandle{ MakeRenderHandleValue(RenderHandleType::Mesh, RenderHandleSubType::None, m.slot.generation, i) };
				}
			}
			return {};
		}

		static void DestroyMeshResource(MeshResource& m) {
			u16 nextGen = m.slot.generation + 1;
			if(nextGen == 0) nextGen = 1;

			Render_DestroyBuffer(m.vertexBuffer);
			m.vertexBuffer = {};

			Render_DestroyBuffer(m.indexBuffer);
			m.indexBuffer = {};

			m = {};
			m.slot.generation = nextGen;
		}

		static void DestroyAllMeshes() {
			for(u32 i = 1; i < kMaxMeshes; ++i) {
				if(g_render.meshes[i].slot.alive)
					DestroyMeshResource(g_render.meshes[i]);
			}
		}

		///

		static void UpdateViewportAndScissor() {
			g_render.viewport.TopLeftX = 0.0f;
			g_render.viewport.TopLeftY = 0.0f;
			g_render.viewport.Width = static_cast<float>(g_render.width);
			g_render.viewport.Height = static_cast<float>(g_render.height);
			g_render.viewport.MinDepth = 0.0f;
			g_render.viewport.MaxDepth = 1.0f;

			g_render.scissorRect.left = 0;
			g_render.scissorRect.top = 0;
			g_render.scissorRect.right = static_cast<LONG>(g_render.width);
			g_render.scissorRect.bottom = static_cast<LONG>(g_render.height);
		}

		static bool CreateFactory() {
			UINT flags = 0;

#if defined(_DEBUG)
			if(g_render.debugEnabled)
				flags |= DXGI_CREATE_FACTORY_DEBUG;
#endif		
			DX12_TRY(CreateDXGIFactory2(flags, IID_PPV_ARGS(&g_render.factory)));
			return true;
		}

		static bool PickAdapter() {
			ENGINE_ASSERT(g_render.factory);

			for(UINT i = 0;; ++i) {
				IDXGIAdapter1* adapter = nullptr;
				const HRESULT enumHr = g_render.factory->EnumAdapters1(i, &adapter);
				
				if(enumHr == DXGI_ERROR_NOT_FOUND)
					break;

				if(FAILED(enumHr))
					continue;

				DXGI_ADAPTER_DESC1 desc = {};
				adapter->GetDesc1(&desc);

				if(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
					adapter->Release();
					continue;
				}

				const HRESULT testHr = D3D12CreateDevice(
					adapter,
					D3D_FEATURE_LEVEL_12_0,
					__uuidof(ID3D12Device),
					nullptr);

				if(SUCCEEDED(testHr)) {
					g_render.adapter = adapter;
					ENGINE_LOG_INFO("[Render/D3D12] Adapter selected");
					return true;
				}

				adapter->Release();
			}

			ENGINE_LOG_ERROR("[Render/D3D12] Failed to find suitable hardware adapter");
			return false;
		}

		static bool CreateDevice() {
			ENGINE_ASSERT(g_render.adapter);

			DX12_TRY(D3D12CreateDevice(g_render.adapter, D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&g_render.device)));

			return true;
		}

		static bool CreateCommandQueue() {
			D3D12_COMMAND_QUEUE_DESC desc = {};
			desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
			desc.Priority = D3D12_COMMAND_QUEUE_PRIORITY_NORMAL;
			desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
			desc.NodeMask = 0;

			DX12_TRY(g_render.device->CreateCommandQueue(&desc, IID_PPV_ARGS(&g_render.cmdQueue)));
			return true;  
		}

		static bool CheckTearingSupport() {
			ENGINE_ASSERT(g_render.factory);

			IDXGIFactory5* factory5 = nullptr;
			const HRESULT qiHr = g_render.factory->QueryInterface(IID_PPV_ARGS(&factory5));
			if(FAILED(qiHr))
				return false;

			BOOL allowTearing = FALSE;
			const HRESULT checkHr = factory5->CheckFeatureSupport(
				DXGI_FEATURE_PRESENT_ALLOW_TEARING,
				&allowTearing,
				sizeof(allowTearing));

			factory5->Release();
			return SUCCEEDED(checkHr) && allowTearing == TRUE;
		}

		static bool CreateSwapChain() {
			DXGI_SWAP_CHAIN_DESC1 desc = {};
			desc.Width = g_render.width;
			desc.Height = g_render.height;
			desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
			desc.Stereo = FALSE;
			desc.SampleDesc.Count = 1;
			desc.SampleDesc.Quality = 0;
			desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			desc.BufferCount = g_render.backBufferCount;
			desc.Scaling = DXGI_SCALING_STRETCH;
			desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
			desc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
			desc.Flags = g_render.allowTearingEnabled ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

			IDXGISwapChain1* swapchain1 = nullptr;
			const HRESULT hr = g_render.factory->CreateSwapChainForHwnd(
				g_render.cmdQueue,
				ToHWND(g_render.windowHandle),
				&desc,
				nullptr,
				nullptr,
				&swapchain1);

			if(FAILED(hr)) {
				ENGINE_LOG_ERROR("[Render/D3D12] CreateSwapChainForHwnd failed (hr=0x%08X)", (u32)hr);
				return false;
			}

			const HRESULT qiHr = swapchain1->QueryInterface(IID_PPV_ARGS(&g_render.swapchain));
			swapchain1->Release();

			if(FAILED(qiHr)) {
				ENGINE_LOG_ERROR("[Render/D3D12] Swapchain QueryInterface failed (hr=0x%08X)", (u32)qiHr);
				return false;
			}

			g_render.frameIndex = g_render.swapchain->GetCurrentBackBufferIndex();
			return true;
		}

		static bool CreateRTVHeap() {
			D3D12_DESCRIPTOR_HEAP_DESC desc = {};
			desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
			desc.NumDescriptors = g_render.backBufferCount;
			desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
			desc.NodeMask = 0;

			DX12_TRY(g_render.device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_render.rtvHeap)));
			g_render.rtvDescriptorSize = g_render.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

			return true;
		}

		static bool CreateDSVHeap() {
			D3D12_DESCRIPTOR_HEAP_DESC desc = {};
			desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
			desc.NumDescriptors = 1;
			desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
			desc.NodeMask = 0;

			DX12_TRY(g_render.device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_render.dsvHeap)));
			return true;
		}

		static bool CreateBackBuffers() {
			ENGINE_ASSERT(g_render.device);
			ENGINE_ASSERT(g_render.rtvHeap);

			D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = g_render.rtvHeap->GetCPUDescriptorHandleForHeapStart();

			for(u32 i = 0; i < g_render.backBufferCount; ++i) {
				ENGINE_ASSERT(g_render.frames[i].backBuffer == nullptr);

				DX12_TRY(g_render.swapchain->GetBuffer(i, IID_PPV_ARGS(&g_render.frames[i].backBuffer)));

				g_render.device->CreateRenderTargetView(g_render.frames[i].backBuffer, nullptr, rtvHandle);
				rtvHandle.ptr += g_render.rtvDescriptorSize;
			}

			return true;
		}

		static bool CreateDepthBuffer() {
			ENGINE_ASSERT(g_render.device);
			ENGINE_ASSERT(g_render.dsvHeap);
			ENGINE_ASSERT(g_render.width > 0);
			ENGINE_ASSERT(g_render.height > 0);
			ENGINE_ASSERT(g_render.depthBuffer == nullptr);

			D3D12_HEAP_PROPERTIES heapProps = {};
			heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
			heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
			heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
			heapProps.CreationNodeMask = 1;
			heapProps.VisibleNodeMask = 1;

			D3D12_RESOURCE_DESC desc = {};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
			desc.Alignment = 0;
			desc.Width = g_render.width;
			desc.Height = g_render.height;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.Format = g_render.depthFormat;
			desc.SampleDesc.Count = 1;
			desc.SampleDesc.Quality = 0;
			desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
			desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

			D3D12_CLEAR_VALUE clearValue = {};
			clearValue.Format = g_render.depthFormat;
			clearValue.DepthStencil.Depth = 1.0f;
			clearValue.DepthStencil.Stencil = 0;

			DX12_TRY(g_render.device->CreateCommittedResource(
				&heapProps,
				D3D12_HEAP_FLAG_NONE,
				&desc,
				D3D12_RESOURCE_STATE_DEPTH_WRITE,
				&clearValue,
				IID_PPV_ARGS(&g_render.depthBuffer)));

			D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
			dsvDesc.Format = g_render.depthFormat;
			dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
			dsvDesc.Flags = D3D12_DSV_FLAG_NONE;

			g_render.device->CreateDepthStencilView(
				g_render.depthBuffer,
				&dsvDesc,
				g_render.dsvHeap->GetCPUDescriptorHandleForHeapStart());

			return true;
		}

		static void DestroyBackBuffers() {
			for(u32 i = 0; i < g_render.backBufferCount; ++i)
				SafeRelease(g_render.frames[i].backBuffer);
		}

		static void DestroyDepthBuffer() {
			SafeRelease(g_render.depthBuffer);
		}

		static bool CreateCommandObjects() {
			for(u32 i = 0; i < g_render.backBufferCount; ++i) {
				DX12_TRY(g_render.device->CreateCommandAllocator(
					D3D12_COMMAND_LIST_TYPE_DIRECT,
					IID_PPV_ARGS(&g_render.frames[i].cmdAllocator)));
			}

			DX12_TRY(g_render.device->CreateCommandList(
				0,
				D3D12_COMMAND_LIST_TYPE_DIRECT,
				g_render.frames[0].cmdAllocator,
				nullptr,
				IID_PPV_ARGS(&g_render.cmdList)));

			DX12_TRY(g_render.cmdList->Close());
			return true;
			
		}

		static bool CreateFence() {
			DX12_TRY(g_render.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_render.frameFence)));

			g_render.fenceEvent = CreateEventA(nullptr, FALSE, FALSE, nullptr);
			if(!g_render.fenceEvent) {
				ENGINE_LOG_ERROR("[Render/D3D12] CreateEventA failed");
				return false;
			}

			return true;
		}

		static bool CreateDefaultGraphicsRootSignature(ID3D12RootSignature** outRootSig) {
			ENGINE_ASSERT(outRootSig);
			*outRootSig = nullptr;

			D3D12_ROOT_PARAMETER params[2] = {};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].Descriptor.ShaderRegister = 0;
			params[0].Descriptor.RegisterSpace = 0;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[1].Descriptor.ShaderRegister = 1;
			params[1].Descriptor.RegisterSpace = 0;
			params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			D3D12_ROOT_SIGNATURE_DESC desc = {};
			desc.NumParameters = 2;
			desc.pParameters = params;
			desc.NumStaticSamplers = 0;
			desc.pStaticSamplers = nullptr;
			desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

			ID3DBlob* serialized = nullptr;
			ID3DBlob* error = nullptr;
		
			const HRESULT hr = D3D12SerializeRootSignature(
				&desc,
				D3D_ROOT_SIGNATURE_VERSION_1,
				&serialized,
				&error);

			if(FAILED(hr)) {
				if(error) {
					const char* msg = static_cast<const char*>(error->GetBufferPointer());
					ENGINE_LOG_ERROR("[Render/D3D12] Root signature serialization failed: %s",
						msg ? msg : "<no message>");
				}
				else {
					DX12_LOG_FAILURE("D3D12SerializeRootSignature", hr);
				}

				SafeRelease(serialized);
				SafeRelease(error);
				return false;
			}
			
			SafeRelease(error);

			const HRESULT createHr = g_render.device->CreateRootSignature(
				0,
				serialized->GetBufferPointer(),
				serialized->GetBufferSize(),
				IID_PPV_ARGS(outRootSig));

			SafeRelease(serialized);

			if(FAILED(createHr)) {
				DX12_LOG_FAILURE("CreateRootSignature", createHr);
				return false;
			}
			return true;
		}

		//////////////////////////////

		static void WaitForFenceValue(u64 value) {
			ENGINE_ASSERT(g_render.frameFence);
			ENGINE_ASSERT(g_render.fenceEvent);

			if(g_render.frameFence->GetCompletedValue() >= value)
				return;

			g_render.frameFence->SetEventOnCompletion(value, g_render.fenceEvent);
			WaitForSingleObject(g_render.fenceEvent, INFINITE);
		}

		static void WaitForCurrentFrame() {
			ENGINE_ASSERT(g_render.frameIndex < g_render.backBufferCount);

			FrameContext& frame = g_render.frames[g_render.frameIndex];
			if(frame.fenceValue != 0)
				WaitForFenceValue(frame.fenceValue);
		}

		static void WaitForGPUIdle() {
			ENGINE_ASSERT(g_render.cmdQueue);
			ENGINE_ASSERT(g_render.frameFence);

			const u64 value = g_render.nextFenceValue++;
			g_render.cmdQueue->Signal(g_render.frameFence, value);
			WaitForFenceValue(value);
		}

		///

		static bool UploadGPUReadOnlyBufferData(ID3D12Resource* dstResource, const void* data, u64 size) {
			ENGINE_ASSERT(dstResource);
			ENGINE_ASSERT(data);
			ENGINE_ASSERT(size > 0);

			D3D12_HEAP_PROPERTIES uploadHeapProps = {};
			uploadHeapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
			uploadHeapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
			uploadHeapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
			uploadHeapProps.CreationNodeMask = 1;
			uploadHeapProps.VisibleNodeMask = 1;

			D3D12_RESOURCE_DESC uploadDesc = {};
			uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			uploadDesc.Width = size;
			uploadDesc.Height = 1;
			uploadDesc.DepthOrArraySize = 1;
			uploadDesc.MipLevels = 1;
			uploadDesc.Format = DXGI_FORMAT_UNKNOWN;
			uploadDesc.SampleDesc.Count = 1;
			uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

			ID3D12Resource* uploadResource = nullptr;
			const HRESULT hr = g_render.device->CreateCommittedResource(
				&uploadHeapProps,
				D3D12_HEAP_FLAG_NONE,
				&uploadDesc,
				D3D12_RESOURCE_STATE_GENERIC_READ,
				nullptr,
				IID_PPV_ARGS(&uploadResource));

			if(FAILED(hr)) {
				DX12_LOG_FAILURE("CreateCommittedResource(Upload)", hr);
				return false;
			}

			void* mapped = nullptr;
			D3D12_RANGE readRange = { 0, 0 };
			const HRESULT mapHr = uploadResource->Map(0, &readRange, &mapped);
			if(FAILED(mapHr)) {
				DX12_LOG_FAILURE("Map(Upload)", mapHr);
				SafeRelease(uploadResource);
				return false;
			}

			std::memcpy(mapped, data, static_cast<size_t>(size));
			uploadResource->Unmap(0, nullptr);

			FrameContext& frame = g_render.frames[g_render.frameIndex];

			WaitForCurrentFrame();

			DX12_CHECK(frame.cmdAllocator->Reset());
			DX12_CHECK(g_render.cmdList->Reset(frame.cmdAllocator, nullptr));

			D3D12_RESOURCE_BARRIER toCopyDest = {};
			toCopyDest.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			toCopyDest.Transition.pResource = dstResource;
			toCopyDest.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			toCopyDest.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
			toCopyDest.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;

			g_render.cmdList->ResourceBarrier(1, &toCopyDest);
			g_render.cmdList->CopyBufferRegion(dstResource, 0, uploadResource, 0, size);

			D3D12_RESOURCE_BARRIER toGenericRead = {};
			toGenericRead.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			toGenericRead.Transition.pResource = dstResource;
			toGenericRead.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			toGenericRead.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
			toGenericRead.Transition.StateAfter = D3D12_RESOURCE_STATE_GENERIC_READ;

			g_render.cmdList->ResourceBarrier(1, &toGenericRead);

			DX12_CHECK(g_render.cmdList->Close());

			ID3D12CommandList* lists[] = { g_render.cmdList };
			g_render.cmdQueue->ExecuteCommandLists(1, lists);

			const u64 signalValue = g_render.nextFenceValue++;
			DX12_CHECK(g_render.cmdQueue->Signal(g_render.frameFence, signalValue));
			WaitForFenceValue(signalValue);

			SafeRelease(uploadResource);
			return true;
		}

		static ID3D12Resource* GetCurrentBackBuffer() {
			ENGINE_ASSERT(g_render.frameIndex < g_render.backBufferCount);
			return g_render.frames[g_render.frameIndex].backBuffer;
		}

		static void TransitionCurrentBackBuffer(D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
			D3D12_RESOURCE_BARRIER barrier = {};

			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
			barrier.Transition.pResource = GetCurrentBackBuffer();
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = before;
			barrier.Transition.StateAfter = after;

			g_render.cmdList->ResourceBarrier(1, &barrier);
		}

		static D3D12_CPU_DESCRIPTOR_HANDLE GetCurrentBackBufferRTV() {
			D3D12_CPU_DESCRIPTOR_HANDLE handle = g_render.rtvHeap->GetCPUDescriptorHandleForHeapStart();

			handle.ptr += static_cast<SIZE_T>(g_render.frameIndex) * static_cast<SIZE_T>(g_render.rtvDescriptorSize);
			return handle;
		}

		static D3D12_CPU_DESCRIPTOR_HANDLE GetDepthDSV() {
			ENGINE_ASSERT(g_render.dsvHeap);
			return g_render.dsvHeap->GetCPUDescriptorHandleForHeapStart();
		}

	}

	/////////////////

	static void ReportLiveObjects() {
#if defined(_DEBUG)
		if(g_render.device) {
			ID3D12DebugDevice* debugDevice = nullptr;
			if(SUCCEEDED(g_render.device->QueryInterface(IID_PPV_ARGS(&debugDevice)))) {
				debugDevice->ReportLiveDeviceObjects(
					D3D12_RLDO_DETAIL | D3D12_RLDO_IGNORE_INTERNAL);
				debugDevice->Release();
			}
		}

		IDXGIDebug1* dxgiDebug = nullptr;
		if(SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiDebug)))) {
			dxgiDebug->ReportLiveObjects(DXGI_DEBUG_ALL, DXGI_DEBUG_RLO_DETAIL);
			dxgiDebug->Release();
		}
#endif
	}

	static void DrawMesh(MeshHandle handle) {
		MeshResource* m = GetMeshResource(handle);
		ENGINE_ASSERT(m);

		BufferResource* vb = GetBufferResource(m->vertexBuffer);
		ENGINE_ASSERT(vb);

		D3D12_VERTEX_BUFFER_VIEW vbView = {};
		vbView.BufferLocation = vb->gpuAddress;
		vbView.SizeInBytes = static_cast<UINT>(vb->size);
		vbView.StrideInBytes = m->vertexStride;

		g_render.cmdList->IASetPrimitiveTopology(ToD3DPrimitiveTopology(m->topology));
		g_render.cmdList->IASetVertexBuffers(0, 1, &vbView);

		if(GetRenderHandleIndex(m->indexBuffer.value) != 0) {
			BufferResource* ib = GetBufferResource(m->indexBuffer);
			ENGINE_ASSERT(ib);

			D3D12_INDEX_BUFFER_VIEW ibView = {};
			ibView.BufferLocation = ib->gpuAddress;
			ibView.SizeInBytes = static_cast<UINT>(ib->size);
			ibView.Format = (m->indexFormat == IndexFormat::UInt16)
				? DXGI_FORMAT_R16_UINT
				: DXGI_FORMAT_R32_UINT;

			g_render.cmdList->IASetIndexBuffer(&ibView);
			g_render.cmdList->DrawIndexedInstanced(m->indexCount, 1, 0, 0, 0);
		}
		else {
			g_render.cmdList->DrawInstanced(m->vertexCount, 1, 0, 0);
		}
	}

	static bool SameConstantBufferBinding(const ConstantBufferBinding& a, const ConstantBufferBinding& b) {
		return a.handle.value == b.handle.value && a.offset == b.offset;
	}

	static u64 MakeDrawSortKey(const DrawItem& item) {
		const u64 pipelineIndex = static_cast<u64>(GetRenderHandleIndex(item.pipeline.value));
		const u64 meshIndex = static_cast<u64>(GetRenderHandleIndex(item.mesh.value));

		// Current order: pipeline -> mesh
		return (pipelineIndex << 32) | meshIndex;
	}

	static void ExecuteRenderQueue() {
		PipelineHandle boundPipeline = {};
		ConstantBufferBinding boundPassCB = {};
		ConstantBufferBinding boundObjectCB = {};

		IntroSort(g_render.drawItems, g_render.drawItemCount);

		for(u32 i = 0; i < g_render.drawItemCount; ++i) {
			const DrawItem& item = g_render.drawItems[i];

			PipelineResource* p = GetPipelineResource(item.pipeline);
			ENGINE_ASSERT(p);

			if(item.passCB.handle.value == 0 || item.objectCB.handle.value == 0) {
				ENGINE_LOG_ERROR("[Render] ExecuteRenderQueue skipped draw: missing constant buffer");
				continue;
			}

			ENGINE_ASSERT(IsRenderHandleType(item.passCB.handle, RenderHandleType::Buffer));
			ENGINE_ASSERT(IsRenderHandleType(item.objectCB.handle, RenderHandleType::Buffer));
			ENGINE_ASSERT(IsRenderHandleSubType(item.passCB.handle, RenderHandleSubType::ConstantBuffer));
			ENGINE_ASSERT(IsRenderHandleSubType(item.objectCB.handle, RenderHandleSubType::ConstantBuffer));
			ENGINE_ASSERT((item.passCB.offset % 256) == 0);
			ENGINE_ASSERT((item.objectCB.offset % 256) == 0);

			BufferResource* passBuffer = GetBufferResource(item.passCB.handle);
			BufferResource* objectBuffer = GetBufferResource(item.objectCB.handle);

			ENGINE_ASSERT(passBuffer);
			ENGINE_ASSERT(objectBuffer);

			if(boundPipeline.value != item.pipeline.value) {
				g_render.cmdList->SetGraphicsRootSignature(p->rootSig);
				g_render.cmdList->SetPipelineState(p->pso);
				boundPipeline = item.pipeline;

				boundPassCB = {};
				boundObjectCB = {};
			}

			if(!SameConstantBufferBinding(boundPassCB, item.passCB)) {
				g_render.cmdList->SetGraphicsRootConstantBufferView(0, passBuffer->gpuAddress + item.passCB.offset);
				boundPassCB = item.passCB;
			}

			if(!SameConstantBufferBinding(boundObjectCB, item.objectCB)) {
				g_render.cmdList->SetGraphicsRootConstantBufferView(1, objectBuffer->gpuAddress + item.objectCB.offset);
				boundObjectCB = item.objectCB;
			}

			DrawMesh(item.mesh);
		}

		g_render.drawItemCount = 0;
	}

	void Render_Shutdown() {
		if(!g_render.initialized && !g_render.device && !g_render.factory)
			return;

		if(g_render.cmdQueue && g_render.frameFence && g_render.fenceEvent)
			WaitForGPUIdle();

		DestroyAllPipelines();
		DestroyAllShaders();
		DestroyAllMeshes();
		DestroyFrameConstantBuffer();
		DestroyAllBuffers();

		DestroyBackBuffers();
		DestroyDepthBuffer();

		for(u32 i = 0; i < kMaxFramesInFlight; ++i) {
			SafeRelease(g_render.frames[i].cmdAllocator);
			g_render.frames[i].fenceValue = 0;
		}

		SafeRelease(g_render.cmdList);
		SafeRelease(g_render.rtvHeap);
		SafeRelease(g_render.dsvHeap);

		SafeRelease(g_render.swapchain);
		SafeRelease(g_render.cmdQueue);
		SafeRelease(g_render.frameFence);
		SafeRelease(g_render.device);
		SafeRelease(g_render.adapter);
		SafeRelease(g_render.factory);

		if(g_render.fenceEvent) {
			CloseHandle(g_render.fenceEvent);
			g_render.fenceEvent = nullptr;
		}

#if defined(_DEBUG)
		ReportLiveObjects();
#endif

		g_render = {};
		ENGINE_LOG_INFO("[Render/D3D12] Shutdown complete");
	}

	bool Render_Init(const RenderInitDesc& desc) {

		if(!desc.windowHandle) {
			ENGINE_LOG_ERROR("[Render/D3D12] Render_Init failed: windowHandle is null");
			return false;
		}

		if(desc.width == 0 || desc.height == 0) {
			ENGINE_LOG_ERROR("[Render/D3D12] Render_Init failed: invalid size %ux%u", desc.width, desc.height);
			return false;
		}

		if(desc.backBufferCount == 0 || desc.backBufferCount > kMaxFramesInFlight) {
			ENGINE_LOG_ERROR("[Render/D3D12] Render_Init failed: backBufferCount=%u invalid", desc.backBufferCount);
			return false;
		}

		g_render = {};
		g_render.windowHandle = desc.windowHandle;
		g_render.width = desc.width;
		g_render.height = desc.height;
		g_render.backBufferCount = desc.backBufferCount;
		g_render.debugEnabled = desc.enableDebug;
		g_render.vsync = desc.vsync;
		g_render.allowTearingRequested = desc.allowTearing;

		if(g_render.debugEnabled)
			EnableDebugLayer();

		if(!CreateFactory()) goto fail;

		g_render.allowTearingSupported = CheckTearingSupport();
		g_render.allowTearingEnabled = g_render.allowTearingRequested && g_render.allowTearingSupported;

		ENGINE_LOG_INFO(
			"[Render/D3D12] Tearing: requested=%d supported=%d enabled=%d",
			g_render.allowTearingRequested ? 1 : 0,
			g_render.allowTearingSupported ? 1 : 0,
			g_render.allowTearingEnabled ? 1 : 0);

		if(!PickAdapter()) goto fail;
		if(!CreateDevice()) goto fail;
		if(!CreateCommandQueue()) goto fail;
		if(!CreateSwapChain()) goto fail;
		if(!CreateRTVHeap()) goto fail;
		if(!CreateDSVHeap()) goto fail;
		if(!CreateBackBuffers()) goto fail;
		if(!CreateDepthBuffer()) goto fail;
		if(!CreateFrameConstantBuffer()) goto fail;
		if(!CreateCommandObjects()) goto fail;
		if(!CreateFence()) goto fail;

		UpdateViewportAndScissor();

		g_render.initialized = true;
		ENGINE_LOG_INFO("[Render/D3D12] Init complete");
		return true;

	fail:
		Render_Shutdown();
		return false;
	}

	void Render_BeginFrame() {
		ENGINE_ASSERT(g_render.initialized);
		g_render.frameCBOffset = 0;

		g_render.frameIndex = g_render.swapchain->GetCurrentBackBufferIndex();
		WaitForCurrentFrame();

		FrameContext& frame = g_render.frames[g_render.frameIndex];

		// Clear Frame
		DX12_CHECK(frame.cmdAllocator->Reset());
		DX12_CHECK(g_render.cmdList->Reset(frame.cmdAllocator, nullptr));

		g_render.cmdList->RSSetViewports(1, &g_render.viewport);
		g_render.cmdList->RSSetScissorRects(1, &g_render.scissorRect);

		TransitionCurrentBackBuffer(D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);

		D3D12_CPU_DESCRIPTOR_HANDLE rtv = GetCurrentBackBufferRTV();
		D3D12_CPU_DESCRIPTOR_HANDLE dsv = GetDepthDSV();

		g_render.cmdList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

		const float clearColor[4] = { 0.08f, 0.08f, 0.14f, 1.0f };
		g_render.cmdList->ClearRenderTargetView(rtv, clearColor, 0, nullptr);
		g_render.cmdList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	}

	void Render_EndFrame() {
		ENGINE_ASSERT(g_render.initialized);

		FrameContext& frame = g_render.frames[g_render.frameIndex];

		ExecuteRenderQueue();

		TransitionCurrentBackBuffer(D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);

		DX12_CHECK(g_render.cmdList->Close());

		ID3D12CommandList* commandLists[] = { g_render.cmdList };
		g_render.cmdQueue->ExecuteCommandLists(1, commandLists);

		const u64 signalValue = g_render.nextFenceValue++;
		DX12_CHECK(g_render.cmdQueue->Signal(g_render.frameFence, signalValue));

		frame.fenceValue = signalValue;
	}

	void Render_Present() {
		ENGINE_ASSERT(g_render.initialized);

		const UINT syncInterval = g_render.vsync ? 1u : 0u;
		const UINT presentFlags = (!g_render.vsync && g_render.allowTearingEnabled) ? DXGI_PRESENT_ALLOW_TEARING : 0u;

		DX12_CHECK(g_render.swapchain->Present(syncInterval, presentFlags));
	}

	void Render_Resize(u32 width, u32 height) {
		if(!g_render.initialized)
			return;

		if(width == 0 || height == 0)
			return;

		if(width == g_render.width && height == g_render.height)
			return;

		WaitForGPUIdle();
		DestroyBackBuffers();
		DestroyDepthBuffer();

		for(u32 i = 0; i < g_render.backBufferCount; ++i)
			g_render.frames[i].fenceValue = 0;

		g_render.width = width;
		g_render.height = height;

		const UINT swapchainFlags = g_render.allowTearingEnabled ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

		DX12_CHECK(g_render.swapchain->ResizeBuffers(
			g_render.backBufferCount,
			g_render.width,
			g_render.height,
			DXGI_FORMAT_R8G8B8A8_UNORM,
			swapchainFlags));

		g_render.frameIndex = g_render.swapchain->GetCurrentBackBufferIndex();

		bool ok = CreateBackBuffers();
		ENGINE_ASSERT(ok);

		ok = CreateDepthBuffer();
		ENGINE_ASSERT(ok);

		UpdateViewportAndScissor();

		ENGINE_LOG_INFO("[Render/D3D12] Resize complete: %ux%u", g_render.width, g_render.height);
	}

	u32 Render_GetWidth() {
		return g_render.width;
	}

	u32 Render_GetHeight() {
		return g_render.height;
	}

	bool Render_IsVsyncEnabled() {
		return g_render.vsync;
	}

	bool Render_IsTearingEnabled() {
		return g_render.allowTearingEnabled;
	}

	/// shaders

	ShaderHandle Render_CreateShader(const ShaderDesc& desc) {
		if(!desc.path || !desc.entry) {
			ENGINE_LOG_ERROR("[Render] CreateShader failed: path or entry is null");
			return {};
		}

		if(desc.stage == ShaderStage::Unknown) {
			ENGINE_LOG_ERROR("[Render] CreateShader failed: stage is Unknown");
			return {};
		}

		ShaderHandle handle;

		switch(desc.stage) {
			case(ShaderStage::Vertex): 
			{
				handle = AllocVertexShaderHandle();
				break;
			}
			case(ShaderStage::Pixel):
			{
				handle = AllocPixelShaderHandle();
				break;
			}
			case(ShaderStage::Geometry):
			{
				handle = AllocGeometryShaderHandle();
				break;
			}
			case(ShaderStage::Hull):
			{
				handle = AllocHullShaderHandle();
				break;
			}
			case(ShaderStage::Domain):
			{
				handle = AllocDomainShaderHandle();
				break;
			}
			case(ShaderStage::Compute):
			{
				handle = AllocComputeShaderHandle();
				break;
			}
			default:
				ENGINE_LOG_ERROR("[Render] CreateShader failed: stage is Unknown");
				return {};
		}

		if(handle.value == 0) {
			ENGINE_LOG_ERROR("[Render] CreateShader failed: no free shader slots");
			return {};
		}

		ShaderResource& s = g_render.shaders[GetRenderHandleIndex(handle.value)];
		s.stage = desc.stage;

		if(!CompileShaderFromDesc(desc, &s.bytecode)) {
			DestroyShaderResource(s);
			return {};
		}

		return handle;
	}

	void Render_DestroyShader(ShaderHandle handle) {
		ShaderResource* s = GetShaderResource(handle);
		if(s)
			DestroyShaderResource(*s);
	}

	/// buffers

	bool Render_UpdateBuffer(BufferHandle handle, const void* data, u64 size, u64 offset) {
		BufferResource* b = GetBufferResource(handle);
		if(!b) {
			ENGINE_LOG_ERROR("[Render] UpdateBuffer failed: invalid handle");
			return false;
		}

		if(!data) {
			ENGINE_LOG_ERROR("[Render] UpdateBuffer failed: data is null");
			return false;
		}

		if(size == 0)
			return true;

		if(offset > b->size || size > b->size - offset) {
			ENGINE_LOG_ERROR("[Render] UpdateBuffer failed: write out of bounds");
			return false;
		}

		if(b->memoryMode != BufferMemoryMode::CPUWrite ||
			b->cpuAccess != CPUAccessMode::Write ||
			!b->mapped) {
			ENGINE_LOG_ERROR("[Render] UpdateBuffer failed: buffer is not CPU writable");
			return false;
		}

		std::memcpy(static_cast<u8*>(b->mapped) + offset, data, static_cast<size_t>(size));
		return true;
	}

	BufferHandle Render_CreateBuffer(const BufferDesc& desc) {
		if(desc.size == 0) {
			ENGINE_LOG_ERROR("[Render] CreateBuffer failed: size is 0");
			return {};
		}

		if(desc.usage == BufferUsage::Unknown) {
			ENGINE_LOG_ERROR("[Render] CreateBuffer failed: usage is Unknown");
			return {};
		}

		RenderHandleSubType subtype;

		switch(desc.usage) {
			case BufferUsage::Vertex:
				subtype = RenderHandleSubType::VertexBuffer;
				break;
			case BufferUsage::Index:
				subtype = RenderHandleSubType::IndexBuffer;
				break;
			case BufferUsage::Constant:
				subtype = RenderHandleSubType::ConstantBuffer;
				break;
			case BufferUsage::Upload:
				subtype = RenderHandleSubType::UploadBuffer;
				break;
			default:
				ENGINE_LOG_ERROR("[Render] CreateBuffer failed: unsupported buffer usage");
				return {};
		}

		BufferMemoryMode resolvedMode = desc.memoryMode;
		if(resolvedMode == BufferMemoryMode::Auto) {
			resolvedMode = (desc.cpuAccess == CPUAccessMode::Write)
				? BufferMemoryMode::CPUWrite
				: BufferMemoryMode::GPUOnly;
		}

		// Readback buffers should not be initialized from CPU data here.
		if(resolvedMode == BufferMemoryMode::CPURead && desc.initialData) {
			ENGINE_LOG_ERROR("[Render] CreateBuffer failed: CPURead buffers cannot use initialData");
			return {};
		}

		BufferHandle handle = AllocBufferHandle(subtype);
		if(handle.value == 0) {
			ENGINE_LOG_ERROR("[Render] CreateBuffer failed: no free buffer slots");
			return {};
		}

		const u32 index = GetRenderHandleIndex(handle.value);
		BufferResource& b = g_render.buffers[index];

		b.usage = desc.usage;
		b.cpuAccess = desc.cpuAccess;
		b.memoryMode = resolvedMode;
		b.size = desc.size;
		b.allocSize = (desc.usage == BufferUsage::Constant)
			? AlignUpU64(desc.size, 256)
			: desc.size;

		D3D12_HEAP_PROPERTIES heapProps = {};
		heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
		heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		heapProps.CreationNodeMask = 1;
		heapProps.VisibleNodeMask = 1;

		D3D12_RESOURCE_STATES initialState = D3D12_RESOURCE_STATE_COMMON;

		switch(resolvedMode) {
			case BufferMemoryMode::CPUWrite:
				heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
				initialState = D3D12_RESOURCE_STATE_GENERIC_READ;
				break;

			case BufferMemoryMode::GPUOnly:
				heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
				// Buffers are effectively created in COMMON anyway.
				initialState = D3D12_RESOURCE_STATE_COMMON;
				break;

			case BufferMemoryMode::CPURead:
				heapProps.Type = D3D12_HEAP_TYPE_READBACK;
				initialState = D3D12_RESOURCE_STATE_COPY_DEST;
				break;

			default:
				ENGINE_LOG_ERROR("[Render] CreateBuffer failed: unsupported memory mode");
				DestroyBufferResource(b);
				return {};
		}

		D3D12_RESOURCE_DESC rd = {};
		rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		rd.Alignment = 0;
		rd.Width = b.allocSize;
		rd.Height = 1;
		rd.DepthOrArraySize = 1;
		rd.MipLevels = 1;
		rd.Format = DXGI_FORMAT_UNKNOWN;
		rd.SampleDesc.Count = 1;
		rd.SampleDesc.Quality = 0;
		rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		rd.Flags = D3D12_RESOURCE_FLAG_NONE;

		const HRESULT hr = g_render.device->CreateCommittedResource(
			&heapProps,
			D3D12_HEAP_FLAG_NONE,
			&rd,
			initialState,
			nullptr,
			IID_PPV_ARGS(&b.resource));

		if(FAILED(hr)) {
			DX12_LOG_FAILURE("CreateCommittedResource(Buffer)", hr);
			DestroyBufferResource(b);
			return {};
		}

		b.gpuAddress = b.resource->GetGPUVirtualAddress();
		DX12_SET_DEBUG_NAME(b.resource, desc.debugName);

		if(resolvedMode == BufferMemoryMode::CPUWrite) {
			D3D12_RANGE readRange = { 0, 0 };
			void* mapped = nullptr;

			const HRESULT mapHr = b.resource->Map(0, &readRange, &mapped);
			if(FAILED(mapHr)) {
				DX12_LOG_FAILURE("ID3D12Resource::Map(Buffer)", mapHr);
				DestroyBufferResource(b);
				return {};
			}

			b.mapped = mapped;

			if(desc.initialData) {
				if(!Render_UpdateBuffer(handle, desc.initialData, desc.size, 0)) {
					DestroyBufferResource(b);
					return {};
				}
			}
		}
		else if(resolvedMode == BufferMemoryMode::GPUOnly) {
			if(desc.initialData) {
				if(!UploadGPUReadOnlyBufferData(b.resource, desc.initialData, desc.size)) {
					DestroyBufferResource(b);
					return {};
				}
			}
		}

		return handle;
	}

	void Render_DestroyBuffer(BufferHandle handle) {
		BufferResource* b = GetBufferResource(handle);
		if(!b)
			return;

		DestroyBufferResource(*b);
	}

	ConstantBufferBinding Render_AllocateConstantBuffer(const void* data, u64 size) {
		if(!data || size == 0) {
			ENGINE_LOG_ERROR("[Render] AllocateConstantBuffer failed: invalid data or size");
			return {};
		}

		if(g_render.frameCB.value == 0) {
			ENGINE_LOG_ERROR("[Render] AllocateConstantBuffer failed: frame CB not created");
			return {};
		}

		const u64 alignedSize = AlignUpU64(size, 256);
		const u64 offset = AlignUpU64(g_render.frameCBOffset, 256);

		if(offset > g_render.frameCBCapacity || alignedSize > g_render.frameCBCapacity - offset) {
			ENGINE_LOG_ERROR("[Render] AllocateConstantBuffer failed: frame CB arena full");
			return {};
		}

		if(!Render_UpdateBuffer(g_render.frameCB, data, size, offset))
			return {};

		g_render.frameCBOffset = offset + alignedSize;

		ConstantBufferBinding binding = {};
		binding.handle = g_render.frameCB;
		binding.offset = offset;
		return binding;
	}

	/// pipeline

	PipelineHandle Render_CreateGraphicsPipeline(const GraphicsPipelineDesc& desc) {
		if(desc.vertexShader.value == 0 || desc.pixelShader.value == 0) {
			ENGINE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: invalid shader handles");
			return {};
		}

		if(!desc.vertexLayout.attributes || desc.vertexLayout.attributeCount == 0 || desc.vertexLayout.stride == 0) {
			ENGINE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: invalid vertex layout");
			return {};
		}

		PipelineHandle handle = AllocPipelineHandle();
		if(handle.value == 0) {
			ENGINE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: no free pipeline slots");
			return {};
		}

		PipelineResource& p = g_render.pipelines[GetRenderHandleIndex(handle.value)];
		p.topology = desc.topology;

		ID3DBlob* vs = GetShaderBytecode(desc.vertexShader);
		ID3DBlob* ps = GetShaderBytecode(desc.pixelShader);

		if(!CreateDefaultGraphicsRootSignature(&p.rootSig)) {
			p = {};
			return {};
		}

		char nameBuf[256];
		snprintf(nameBuf, sizeof(nameBuf), "%s_RS", desc.debugName ? desc.debugName : "Pipeline");
		DX12_SET_DEBUG_NAME(p.rootSig, nameBuf);

		const InputLayoutBuildResult layout = BuildInputLayout(desc.vertexLayout);
		if(layout.count == 0) {
			ENGINE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: unsupported vertex layout");
			DestroyPipelineResource(p);
			return {};
		}

		D3D12_RASTERIZER_DESC raster = {};
		raster.FillMode = ToD3D12FillMode(desc.rasterState.fillMode);
		raster.CullMode = ToD3D12CullMode(desc.rasterState.cullMode);
		raster.FrontCounterClockwise = desc.rasterState.frontCounterClockwise ? TRUE : FALSE;
		raster.DepthBias = desc.rasterState.depthBias;
		raster.DepthBiasClamp = desc.rasterState.depthBiasClamp;
		raster.SlopeScaledDepthBias = desc.rasterState.slopeScaledDepthBias;
		raster.DepthClipEnable = desc.rasterState.depthClipEnable ? TRUE : FALSE;
		raster.MultisampleEnable = desc.rasterState.multisampleEnable ? TRUE : FALSE;
		raster.AntialiasedLineEnable = desc.rasterState.antialiasedLineEnable ? TRUE : FALSE;
		raster.ForcedSampleCount = 0;
		raster.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;

		const RenderTargetBlendDesc& rt = desc.blendState.renderTarget[0];

		D3D12_BLEND_DESC blend = {};
		blend.AlphaToCoverageEnable = desc.blendState.alphaToCoverageEnable ? TRUE : FALSE;
		blend.IndependentBlendEnable = desc.blendState.independentBlendEnable ? TRUE : FALSE;

		D3D12_RENDER_TARGET_BLEND_DESC rtBlend = {};
		rtBlend.BlendEnable = rt.enable ? TRUE : FALSE;
		rtBlend.LogicOpEnable = FALSE;
		rtBlend.SrcBlend = ToD3D12Blend(rt.srcColor);
		rtBlend.DestBlend = ToD3D12Blend(rt.dstColor);
		rtBlend.BlendOp = ToD3D12BlendOp(rt.colorOp);
		rtBlend.SrcBlendAlpha = ToD3D12Blend(rt.srcAlpha);
		rtBlend.DestBlendAlpha = ToD3D12Blend(rt.dstAlpha);
		rtBlend.BlendOpAlpha = ToD3D12BlendOp(rt.alphaOp);
		rtBlend.LogicOp = D3D12_LOGIC_OP_NOOP;
		rtBlend.RenderTargetWriteMask = ToD3D12ColorWriteMask(rt.colorWriteMask);

		blend.RenderTarget[0] = rtBlend;

		D3D12_DEPTH_STENCIL_DESC depth = {};
		depth.DepthEnable = desc.depthState.enable ? TRUE : FALSE;
		depth.DepthWriteMask = desc.depthState.writeEnable ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
		depth.DepthFunc = ToD3D12ComparisonFunc(desc.depthState.compareOp);

		depth.StencilEnable = desc.depthState.stencilEnable ? TRUE : FALSE;
		depth.StencilReadMask = desc.depthState.stencilReadMask;
		depth.StencilWriteMask = desc.depthState.stencilWriteMask;

		depth.FrontFace.StencilFailOp = ToD3D12StencilOp(desc.depthState.frontFace.failOp);
		depth.FrontFace.StencilDepthFailOp = ToD3D12StencilOp(desc.depthState.frontFace.depthFailOp);
		depth.FrontFace.StencilPassOp = ToD3D12StencilOp(desc.depthState.frontFace.passOp);
		depth.FrontFace.StencilFunc = ToD3D12ComparisonFunc(desc.depthState.frontFace.compareOp);

		depth.BackFace.StencilFailOp = ToD3D12StencilOp(desc.depthState.backFace.failOp);
		depth.BackFace.StencilDepthFailOp = ToD3D12StencilOp(desc.depthState.backFace.depthFailOp);
		depth.BackFace.StencilPassOp = ToD3D12StencilOp(desc.depthState.backFace.passOp);
		depth.BackFace.StencilFunc = ToD3D12ComparisonFunc(desc.depthState.backFace.compareOp);

		D3D12_GRAPHICS_PIPELINE_STATE_DESC pso = {};
		pso.pRootSignature = p.rootSig;
		pso.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
		pso.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
		pso.BlendState = blend;
		pso.SampleMask = UINT_MAX;
		pso.RasterizerState = raster;
		pso.DepthStencilState = depth;
		pso.InputLayout = { layout.elements, layout.count };
		pso.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
		pso.PrimitiveTopologyType = ToD3D12PrimitiveTopologyType(desc.topology);
		pso.NumRenderTargets = 1;
		pso.RTVFormats[0] = ToDXGIFormat(desc.colorFormat);
		pso.DSVFormat = ToDXGIFormat(desc.depthFormat);
		pso.SampleDesc.Count = 1;
		pso.SampleDesc.Quality = 0;

		const HRESULT hr = g_render.device->CreateGraphicsPipelineState(
			&pso,
			IID_PPV_ARGS(&p.pso));

		if(FAILED(hr)) {
			DX12_LOG_FAILURE("CreateGraphicsPipelineState", hr);
			DestroyPipelineResource(p);
			return {};
		}

		snprintf(nameBuf, sizeof(nameBuf), "%s_PSO", desc.debugName ? desc.debugName : "Pipeline");
		DX12_SET_DEBUG_NAME(p.pso, nameBuf);

		return handle;
	}

	void Render_DestroyPipeline(PipelineHandle handle) {
		PipelineResource* p = GetPipelineResource(handle);
		if(!p)
			return;

		DestroyPipelineResource(*p);
	}

	// mesh

	MeshHandle Render_CreateMesh(const MeshDesc& desc) {
		if(!desc.vertexData || desc.vertexCount == 0 || desc.vertexStride == 0) {
			ENGINE_LOG_ERROR("[Render] CreateMesh failed: invalid vertex data");
			return {};
		}

		if(!desc.vertexLayout.attributes || desc.vertexLayout.attributeCount == 0 || desc.vertexLayout.stride == 0) {
			ENGINE_LOG_ERROR("[Render] CreateMesh failed: invalid vertex layout");
			return {};
		}

		MeshHandle handle = AllocMeshHandle();
		if(handle.value == 0) {
			ENGINE_LOG_ERROR("[Render] CreateMesh failed: no free mesh slots");
			return {};
		}

		MeshResource& m = g_render.meshes[GetRenderHandleIndex(handle.value)];
		m.vertexCount = desc.vertexCount;
		m.indexCount = desc.indexCount;
		m.vertexStride = desc.vertexStride;
		m.indexFormat = desc.indexFormat;
		m.topology = desc.topology;
		m.vertexLayout = desc.vertexLayout;

		const u64 vbSize = static_cast<u64>(desc.vertexCount) * static_cast<u64>(desc.vertexStride);
		m.vertexBuffer = Render_CreateBuffer(MakeVertexBufferDesc(vbSize, desc.vertexData, desc.debugName ? desc.debugName : "MeshVB"));

		if(m.vertexBuffer.value == 0) {
			ENGINE_LOG_ERROR("[Render] CreateMesh failed: vertex buffer creation failed");
			DestroyMeshResource(m);
			return {};
		}

		if(desc.indexData && desc.indexCount > 0) {
			u32 indexStride = 0;
			switch(desc.indexFormat) {
				case IndexFormat::UInt16: indexStride = 2; break;
				case IndexFormat::UInt32: indexStride = 4; break;
				default:
					ENGINE_LOG_ERROR("[Render] CreateMesh failed: invalid index format");
					DestroyMeshResource(m);
					return {};
			}

			const u64 ibSize = static_cast<u64>(desc.indexCount) * static_cast<u64>(indexStride);
			m.indexBuffer = Render_CreateBuffer(MakeIndexBufferDesc(ibSize, desc.indexData, "MeshIB"));

			if(m.indexBuffer.value == 0) {
				ENGINE_LOG_ERROR("[Render] CreateMesh failed: index buffer creation failed");
				DestroyMeshResource(m);
				return {};
			}
		}

		return handle;
	}

	void Render_DestroyMesh(MeshHandle handle) {
		MeshResource* m = GetMeshResource(handle);
		if(!m)
			return;

		DestroyMeshResource(*m);
	}

	void Render_Submit(const DrawItem& item) {
		if(g_render.drawItemCount >= kMaxDrawItems) {
			ENGINE_LOG_ERROR("[Render] Submit failed: draw queue full");
			return;
		}

		if(item.mesh.value == 0 || item.pipeline.value == 0) {
			ENGINE_LOG_ERROR("[Render] Submit failed: invalid mesh or pipeline");
			return;
		}

		if(item.passCB.handle.value == 0 || item.objectCB.handle.value == 0) {
			ENGINE_LOG_ERROR("[Render] Submit failed: invalid constant buffer");
			return;
		}

		if((item.passCB.offset % 256) != 0 || (item.objectCB.offset % 256) != 0) {
			ENGINE_LOG_ERROR("[Render] Submit failed: constant buffer offset not 256-byte aligned");
			return;
		}

		DrawItem queued = item;

		if(queued.sortKey == 0)
			queued.sortKey = MakeDrawSortKey(queued);

		g_render.drawItems[g_render.drawItemCount++] = queued;
	}

}



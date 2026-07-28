#include <engine_render/render.h>
//#include <engine_render/render_formats.h>
//#include <engine_render/render_math.h>

#include <core/assert.h>
#include <core/log.h>
#include <core/types.h>
#include <core/algorithm.h>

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
		static constexpr Core::u32 kInvalidRootIndex = 0xFFFFFFFFu;

		static constexpr Core::u32 kMaxFramesInFlight = 3;
		static constexpr Core::u32 kMaxBuffers = 1024;
		static constexpr Core::u32 kMaxShaders = 1024;
		static constexpr Core::u32 kMaxPipelines = 1024;
		static constexpr Core::u32 kMaxPipelineLayouts = 256;
		static constexpr Core::u32 kMaxPipelineLayoutBindings = 16;
		static constexpr Core::u32 kMaxMaterials = 1024;
		static constexpr Core::u32 kMaxMeshes = 1024;
		static constexpr Core::u32 kMaxSamplers = 256;
		static constexpr Core::u32 kMaxTextures = 1024;
		static constexpr Core::u32 kMaxDrawItems = 1024;
		static constexpr UINT kCBSize = 256;

		static constexpr Core::u32 kMaxRTVDescriptors = 64;
		static constexpr Core::u32 kMaxDSVDescriptors = 32;
		static constexpr Core::u32 kMaxCBVSRVUAVDescriptors = 8192;
		static constexpr Core::u32 kMaxSamplerDescriptors = 2048;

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
    CORE_LOG_ERROR( \
        "[Render/D3D12] %s failed at %s:%d (hr=0x%08X, %s)", \
        (expr_), __FILE__, __LINE__, (Core::u32)(hr_), HrToString((hr_)))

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
            CORE_ASSERT(false && "DX12_CHECK failed"); \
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

		static bool Utf8ToWide(const char* src, wchar_t* dst, Core::u32 dstCount) {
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
		struct Descriptor {
			Core::u32 index = 0xFFFFFFFFu;

			D3D12_CPU_DESCRIPTOR_HANDLE cpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE gpu{};
		};

		struct ResourceSlot {
			bool alive = false;
			Core::u16 generation = 1;
		};

		struct MeshResource {
			ResourceSlot slot = {};

			BufferHandle vertexBuffer = {};
			BufferHandle indexBuffer = {};

			Core::u32 vertexCount = 0;
			Core::u32 indexCount = 0;
			Core::u32 vertexStride = 0;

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
			PipelineLayoutHandle layout = {};
			ID3D12PipelineState* pso = nullptr;
		};

		struct PipelineLayoutResource {
			ResourceSlot slot = {};
			ID3D12RootSignature* rootSig = nullptr;

			Core::u32 passUniformRootIndex = kInvalidRootIndex;
			Core::u32 objectUniformRootIndex = kInvalidRootIndex;
			Core::u32 materialUniformRootIndex = kInvalidRootIndex;

			Core::u32 materialTextureRootIndex = kInvalidRootIndex;
			Core::u32 materialSamplerRootIndex = kInvalidRootIndex;
		};

		struct MaterialResource {
			ResourceSlot slot = {};
			PipelineHandle pipeline = {};

			MaterialConstants constants = {};
			BufferHandle uniformBuffer = {};
			UniformBinding uniformBinding = {};

			TextureHandle textures[kMaterialTextureSlotCount] = {};
			SamplerHandle samplers[kMaterialTextureSlotCount] = {};

			Descriptor materialTextureTable = {};
			Descriptor materialSamplerTable = {};
		};

		struct BufferResource {
			ResourceSlot slot = {};
			
			BufferUsage usage = BufferUsage::Unknown;
			CPUAccessMode cpuAccess = CPUAccessMode::None;
			BufferMemoryMode memoryMode = BufferMemoryMode::Auto;
			BufferUploadMode uploadMode = BufferUploadMode::None;

			Core::u64 size = 0;
			Core::u64 allocSize = 0;
			Core::u64 uploadOffset = 0;

			ID3D12Resource* resource = nullptr;
			void* mapped = nullptr;
			D3D12_GPU_VIRTUAL_ADDRESS gpuAddress = 0;
		};

		struct DescriptorHeap {
			ID3D12DescriptorHeap* heap = nullptr;

			D3D12_DESCRIPTOR_HEAP_TYPE type{};
			D3D12_DESCRIPTOR_HEAP_FLAGS flags{};

			Core::u32 capacity = 0;
			Core::u32 used = 0;
			Core::u32 descriptorSize = 0;

			bool shaderVisible = false;

			D3D12_CPU_DESCRIPTOR_HANDLE cpuStart{};
			D3D12_GPU_DESCRIPTOR_HANDLE gpuStart{};
		};

		struct SamplerResource {
			ResourceSlot slot = {};
			Descriptor descriptor = {};
		};

		struct TextureResource {
			ResourceSlot slot = {};

			TextureFormat format = TextureFormat::Unknown;
			Core::u32 width = 0;
			Core::u32 height = 0;
			Core::u32 mipLevels = 1;

			ID3D12Resource* resource = nullptr;
			Descriptor srv = {};
		};

		struct FrameContext {
			ID3D12CommandAllocator* cmdAllocator = nullptr;
			ID3D12Resource* backBuffer = nullptr;
			Descriptor rtv = {};
			Core::u64 fenceValue = 0;
		};

		struct RendererState {
			bool initialized = false;

			void* windowHandle = nullptr;

			Core::u32 width = 0;
			Core::u32 height = 0;
			Core::u32 backBufferCount = 0;
			Core::u32 frameIndex = 0;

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

			DescriptorHeap rtvHeap = {};
			DescriptorHeap dsvHeap = {};

			DescriptorHeap cbvSrvUavHeap = {};
			DescriptorHeap samplerHeap = {};

			ID3D12Resource* depthBuffer = nullptr;
			Descriptor depthDSV = {};
			DXGI_FORMAT depthFormat = DXGI_FORMAT_D32_FLOAT;

			ID3D12Fence* frameFence = nullptr;
			HANDLE fenceEvent = nullptr;
			Core::u64 nextFenceValue = 1;

			D3D12_VIEWPORT viewport = {};
			D3D12_RECT scissorRect = {};

			FrameContext frames[kMaxFramesInFlight] = {};
			BufferResource buffers[kMaxBuffers] = {};

			ShaderResource shaders[kMaxShaders] = {};
			PipelineResource pipelines[kMaxPipelines] = {};

			PipelineLayoutResource pipelineLayouts[kMaxPipelineLayouts] = {};
			PipelineLayoutHandle defaultGraphicsPipelineLayout = {};

			SamplerResource samplers[kMaxSamplers] = {};
			SamplerHandle defaultLinearWrapSampler = {};

			TextureResource textures[kMaxTextures] = {};
			TextureHandle defaultWhiteTexture = {};
			TextureHandle defaultBlackTexture = {};
			TextureHandle defaultFlatNormalTexture = {};
			TextureHandle defaultMetallicRoughnessTexture = {};

			MaterialResource materials[kMaxMaterials] = {};
			MeshResource meshes[kMaxMeshes] = {};

			DrawItem drawItems[kMaxDrawItems];
			Core::u32 drawItemCount = 0;
		};

		static RendererState g_render = {};

		/// Descriptor Heap Helpers

		static bool CreateDescriptorHeap(DescriptorHeap* outHeap, D3D12_DESCRIPTOR_HEAP_TYPE type, 
			Core::u32 capacity, bool shaderVisible, const char* debugName) {

			CORE_ASSERT(outHeap);
			CORE_ASSERT(capacity > 0);

			*outHeap = {};

			D3D12_DESCRIPTOR_HEAP_DESC desc = {};
			desc.Type = type;
			desc.NumDescriptors = capacity;
			desc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

			DX12_TRY(g_render.device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&outHeap->heap)));

			outHeap->type = type;
			outHeap->flags = desc.Flags;
			outHeap->capacity = capacity;
			outHeap->descriptorSize = g_render.device->GetDescriptorHandleIncrementSize(type);
			outHeap->shaderVisible = shaderVisible;
			outHeap->cpuStart = outHeap->heap->GetCPUDescriptorHandleForHeapStart();

			if(shaderVisible)
				outHeap->gpuStart = outHeap->heap->GetGPUDescriptorHandleForHeapStart();

			DX12_SET_DEBUG_NAME(outHeap->heap, debugName);

			return true;
		}

		static Descriptor AllocDescriptor(DescriptorHeap& heap) {
			CORE_ASSERT(heap.heap);
			CORE_ASSERT(heap.used < heap.capacity);

			const Core::u32 index = heap.used++;

			Descriptor d = {};
			d.index = index;

			d.cpu.ptr = heap.cpuStart.ptr + (static_cast<SIZE_T>(index) * heap.descriptorSize);

			if(heap.shaderVisible) {
				d.gpu.ptr = heap.gpuStart.ptr + (static_cast<UINT64>(index) * heap.descriptorSize);
			}

			return d;
		}

		static void DestroyDescriptorHeap(DescriptorHeap& heap) {
			SafeRelease(heap.heap);
			heap = {};
		}

		/// Shader Helpers

		static ShaderResource* GetShaderResource(ShaderHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Shader))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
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
			CORE_ASSERT(s);
			CORE_ASSERT(s->bytecode);
			return s->bytecode;
		}

		static ShaderStage GetShaderStage(ShaderHandle handle) {
			ShaderResource* s = GetShaderResource(handle);
			CORE_ASSERT(s);
			return s->stage;
		}

		static ShaderHandle AllocShaderHandle(RenderHandleSubType type) {
			for(Core::u32 i = 1; i < kMaxShaders; ++i) {
				ShaderResource& s = g_render.shaders[i];

				if(!s.slot.alive) {
					const Core::u16 gen = s.slot.generation ? s.slot.generation : 1;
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
			CORE_ASSERT(path);
			CORE_ASSERT(entry);
			CORE_ASSERT(target);
			CORE_ASSERT(outBlob);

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
					CORE_LOG_ERROR("[Render/D3D12] Shader compile failed: %s", msg ? msg : "<no message>");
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
			CORE_ASSERT(outBlob);
			*outBlob = nullptr;

			if(!desc.path || !desc.entry) {
				CORE_LOG_ERROR("[Render/D3D12] CompileShaderFromDesc failed: missing path or entry");
				return false;
			}

			const char* target = ShaderStageToProfile(desc.stage);
			if(!target) {
				CORE_LOG_ERROR("[Render/D3D12] CompileShaderFromDesc failed: unsupported shader stage");
				return false;
			}

			wchar_t widePath[512] = {};
			if(!Utf8ToWide(desc.path, widePath, _countof(widePath))) {
				CORE_LOG_ERROR("[Render/D3D12] Failed to convert shader path to wide string: %s", desc.path);
				return false;
			}

			UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
			if(g_render.debugEnabled)
				flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;

			char cwd[MAX_PATH] = {};
			GetCurrentDirectoryA(MAX_PATH, cwd);

			CORE_LOG_INFO("[Render/D3D12] Current working directory: %s", cwd);
			CORE_LOG_INFO("[Render/D3D12] Compiling shader: %s", desc.path);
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
					CORE_LOG_ERROR("[Render/D3D12] Shader compile failed (%s): %s",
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
			Core::u16 nextGen = s.slot.generation + 1;
			if(nextGen == 0)
				nextGen = 1;

			SafeRelease(s.bytecode);
			s = {};
			s.slot.generation = nextGen;
		}

		static void DestroyAllShaders() {
			for(Core::u32 i = 1; i < kMaxShaders; ++i) {
				if(g_render.shaders[i].slot.alive)
					DestroyShaderResource(g_render.shaders[i]);
			}
		}

		/// Pipeline Helpers

		static PipelineResource* GetPipelineResource(PipelineHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Pipeline))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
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
			for(Core::u32 i = 1; i < kMaxPipelines; ++i) {
				PipelineResource& p = g_render.pipelines[i];

				if(!p.slot.alive) {
					const Core::u16 gen = p.slot.generation ? p.slot.generation : 1;
					p = {};
					p.slot.alive = true;
					p.slot.generation = gen;
					return PipelineHandle{ MakeRenderHandleValue(RenderHandleType::Pipeline, RenderHandleSubType::None, p.slot.generation, i) };
				}
			}
			return {};
		}

		static void DestroyPipelineResource(PipelineResource& p) {
			Core::u16 nextGen = p.slot.generation + 1;
			if(nextGen == 0)
				nextGen = 1;

			SafeRelease(p.pso);
			p = {};
			p.slot.generation = nextGen;
		}

		static void DestroyAllPipelines() {
			for(Core::u32 i = 1; i < kMaxPipelines; ++i) {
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

		static UINT8 ToD3D12ColorWriteMask(Core::u8 mask) {
			UINT8 result = 0;

			if(mask & static_cast<Core::u8>(ColorWriteMask::Red))
				result |= D3D12_COLOR_WRITE_ENABLE_RED;
			if(mask & static_cast<Core::u8>(ColorWriteMask::Green))
				result |= D3D12_COLOR_WRITE_ENABLE_GREEN;
			if(mask & static_cast<Core::u8>(ColorWriteMask::Blue))
				result |= D3D12_COLOR_WRITE_ENABLE_BLUE;
			if(mask & static_cast<Core::u8>(ColorWriteMask::Alpha))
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

		/// Pipeline Layout Helpers

		static bool ValidatePipelineBindingUsage(const PipelineBindingDesc& b) {
			switch(b.usage) {
				case PipelineBindingUsage::Unknown:
					return true;

				case PipelineBindingUsage::PassUniforms:
				case PipelineBindingUsage::ObjectUniforms:
				case PipelineBindingUsage::MaterialUniforms:
					if(b.kind != PipelineBinding::UniformBuffer) {
						CORE_LOG_ERROR("[Render] Pipeline layout usage requires UniformBuffer binding");
						return false;
					}
					return true;

				case PipelineBindingUsage::MaterialTexture:
					if(b.kind != PipelineBinding::Texture) {
						CORE_LOG_ERROR("[Render] BaseColorTexture usage requires Texture binding");
						return false;
					}
					return true;

				case PipelineBindingUsage::MaterialSampler:
					if(b.kind != PipelineBinding::Sampler) {
						CORE_LOG_ERROR("[Render] BaseColorSampler usage requires Sampler binding");
						return false;
					}
					return true;

				default:
					CORE_LOG_ERROR("[Render] Unknown pipeline binding usage");
					return false;
			}
		}

		static PipelineLayoutResource* GetPipelineLayoutResource(PipelineLayoutHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::PipelineLayout))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxPipelineLayouts)
				return nullptr;

			PipelineLayoutResource& l = g_render.pipelineLayouts[index];

			if(!l.slot.alive)
				return nullptr;

			if(l.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &l;
		}

		static PipelineLayoutHandle AllocPipelineLayoutHandle() {
			for(Core::u32 i = 1; i < kMaxPipelineLayouts; ++i) {
				PipelineLayoutResource& l = g_render.pipelineLayouts[i];

				if(!l.slot.alive) {
					const Core::u16 gen = l.slot.generation ? l.slot.generation : 1;

					l = {};
					l.slot.alive = true;
					l.slot.generation = gen;

					return PipelineLayoutHandle{
						MakeRenderHandleValue(
							RenderHandleType::PipelineLayout,
							RenderHandleSubType::None,
							gen,
							i)
					};
				}
			}

			return {};
		}

		static void DestroyPipelineLayoutResource(PipelineLayoutResource& l) {
			Core::u16 nextGen = l.slot.generation + 1;
			if(nextGen == 0)
				nextGen = 1;

			SafeRelease(l.rootSig);

			l = {};
			l.slot.generation = nextGen;
		}

		static void DestroyAllPipelineLayouts() {
			for(Core::u32 i = 1; i < kMaxPipelineLayouts; ++i) {
				if(g_render.pipelineLayouts[i].slot.alive)
					DestroyPipelineLayoutResource(g_render.pipelineLayouts[i]);
			}

			g_render.defaultGraphicsPipelineLayout = {};
		}

		static D3D12_SHADER_VISIBILITY ToD3D12ShaderVisibility(ShaderVisibility visibility) {
			switch(visibility) {
				case ShaderVisibility::Vertex:  return D3D12_SHADER_VISIBILITY_VERTEX;
				case ShaderVisibility::Pixel:   return D3D12_SHADER_VISIBILITY_PIXEL;
				case ShaderVisibility::Compute: return D3D12_SHADER_VISIBILITY_ALL;
				case ShaderVisibility::All:
				default:                        return D3D12_SHADER_VISIBILITY_ALL;
			}
		}

		static bool CreateRootSignatureFromPipelineLayout(const PipelineLayoutDesc& layoutDesc, ID3D12RootSignature** outRootSig) {
			CORE_ASSERT(outRootSig);
			*outRootSig = nullptr;

			if(!layoutDesc.bindings || layoutDesc.bindingCount == 0) {
				CORE_LOG_ERROR("[Render/D3D12] CreateRootSignature failed: empty layout");
				return false;
			}

			if(layoutDesc.bindingCount > kMaxPipelineLayoutBindings) {
				CORE_LOG_ERROR("[Render/D3D12] CreateRootSignature failed: too many bindings");
				return false;
			}

			D3D12_ROOT_PARAMETER params[kMaxPipelineLayoutBindings] = {};
			D3D12_DESCRIPTOR_RANGE ranges[kMaxPipelineLayoutBindings] = {};

			for(Core::u32 i = 0; i < layoutDesc.bindingCount; ++i) {
				const PipelineBindingDesc& b = layoutDesc.bindings[i];

				D3D12_ROOT_PARAMETER& p = params[i];
				p.ShaderVisibility = ToD3D12ShaderVisibility(b.visibility);

				switch(b.kind) {
					case PipelineBinding::UniformBuffer:
					{
						p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
						p.Descriptor.ShaderRegister = b.shaderRegister;
						p.Descriptor.RegisterSpace = b.registerSpace;
						break;
					}

					case PipelineBinding::Texture:
					{
						ranges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
						ranges[i].NumDescriptors = b.descriptorCount;
						ranges[i].BaseShaderRegister = b.shaderRegister;
						ranges[i].RegisterSpace = b.registerSpace;
						ranges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

						p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
						p.DescriptorTable.NumDescriptorRanges = 1;
						p.DescriptorTable.pDescriptorRanges = &ranges[i];
						break;
					}

					case PipelineBinding::Sampler:
					{
						ranges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
						ranges[i].NumDescriptors = b.descriptorCount;
						ranges[i].BaseShaderRegister = b.shaderRegister;
						ranges[i].RegisterSpace = b.registerSpace;
						ranges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

						p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
						p.DescriptorTable.NumDescriptorRanges = 1;
						p.DescriptorTable.pDescriptorRanges = &ranges[i];
						break;
					}

					case PipelineBinding::StorageBuffer:
					{
						ranges[i].RangeType = b.access == PipelineBindingAccess::ReadWrite
							? D3D12_DESCRIPTOR_RANGE_TYPE_UAV
							: D3D12_DESCRIPTOR_RANGE_TYPE_SRV;

						ranges[i].NumDescriptors = b.descriptorCount;
						ranges[i].BaseShaderRegister = b.shaderRegister;
						ranges[i].RegisterSpace = b.registerSpace;
						ranges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

						p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
						p.DescriptorTable.NumDescriptorRanges = 1;
						p.DescriptorTable.pDescriptorRanges = &ranges[i];
						break;
					}

					case PipelineBinding::PushConstants:
					{
						if(b.constantCount32 == 0) {
							CORE_LOG_ERROR("[Render/D3D12] PushConstants binding has zero constantCount32");
							return false;
						}

						p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
						p.Constants.ShaderRegister = b.shaderRegister;
						p.Constants.RegisterSpace = b.registerSpace;
						p.Constants.Num32BitValues = b.constantCount32;
						break;
					}

					default:
						CORE_LOG_ERROR("[Render/D3D12] Unsupported pipeline binding kind");
						return false;
				}
			}

			D3D12_ROOT_SIGNATURE_DESC desc = {};
			desc.NumParameters = layoutDesc.bindingCount;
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
					CORE_LOG_ERROR("[Render/D3D12] Root signature serialization failed: %s",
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

		/// Material Helpers

		static MaterialResource* GetMaterialResource(MaterialHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Material))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxMaterials)
				return nullptr;

			MaterialResource& m = g_render.materials[index];

			if(!m.slot.alive)
				return nullptr;

			if(m.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &m;
		}

		static MaterialHandle AllocMaterialHandle() {
			for(Core::u32 i = 1; i < kMaxMaterials; ++i) {
				MaterialResource& m = g_render.materials[i];

				if(!m.slot.alive) {
					const Core::u16 gen = m.slot.generation ? m.slot.generation : 1;

					m = {};
					m.slot.alive = true;
					m.slot.generation = gen;

					return MaterialHandle{
						MakeRenderHandleValue(
							RenderHandleType::Material,
							RenderHandleSubType::None,
							gen,
							i)
					};
				}
			}

			return {};
		}

		static void DestroyMaterialResource(MaterialResource& m) {
			const Core::u16 nextGen = static_cast<Core::u16>(m.slot.generation + 1);
			const Core::u16 safeNextGen = nextGen == 0 ? 1 : nextGen;

			m = {};
			m.slot.generation = safeNextGen;
		}

		static void DestroyAllMaterials() {
			for(Core::u32 i = 1; i < kMaxMaterials; ++i) {
				if(g_render.materials[i].slot.alive)
					DestroyMaterialResource(g_render.materials[i]);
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
			Core::u32 count = 0;
		};

		static InputLayoutBuildResult BuildInputLayout(const VertexLayoutDesc& layout) {
			InputLayoutBuildResult r = {};

			if(!layout.attributes || layout.attributeCount == 0)
				return r;

			CORE_ASSERT(layout.attributeCount <= 16);

			for(Core::u32 i = 0; i < layout.attributeCount; ++i) {
				const VertexAttributeDesc& a = layout.attributes[i];

				const char* semanticName = ToSemanticName(a.semantic);
				const DXGI_FORMAT dxgiFormat = ToDXGIFormat(a.format);

				CORE_ASSERT(semanticName);
				CORE_ASSERT(dxgiFormat != DXGI_FORMAT_UNKNOWN);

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

		static Core::u64 AlignUpU64(Core::u64 value, Core::u64 alignment) {
			return (value + (alignment - 1)) & ~(alignment - 1);
		}

		static BufferResource* GetBufferResource(BufferHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Buffer))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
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
			CORE_ASSERT(b);
			CORE_ASSERT(b->resource);
			return b->gpuAddress;
		}

		static BufferHandle AllocBufferHandle(RenderHandleSubType type) {
			for(Core::u32 i = 1; i < kMaxBuffers; ++i) {
				BufferResource& b = g_render.buffers[i];

				if(!b.slot.alive) {
					const Core::u16 gen = b.slot.generation ? b.slot.generation : 1;

					b = {};
					b.slot.alive = true;
					b.slot.generation = gen;

					return BufferHandle{ MakeRenderHandleValue(RenderHandleType::Buffer, type, gen, i) };
				}
			}

			return {};
		}

		static void DestroyBufferResource(BufferResource& b) {
			Core::u16 nextGen = b.slot.generation + 1;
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
			for(Core::u32 i = 1; i < kMaxBuffers; ++i) {
				if(g_render.buffers[i].slot.alive)
					DestroyBufferResource(g_render.buffers[i]);
			}
		}
		  
		/// Mesh Helpers

		static MeshResource* GetMeshResource(MeshHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Mesh))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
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
			for(Core::u32 i = 1; i < kMaxMeshes; ++i) {
				MeshResource& m = g_render.meshes[i];

				if(!m.slot.alive) {
					const Core::u16 gen = m.slot.generation ? m.slot.generation : 1;
					m = {};
					m.slot.alive = true;
					m.slot.generation = gen;
					return MeshHandle{ MakeRenderHandleValue(RenderHandleType::Mesh, RenderHandleSubType::None, m.slot.generation, i) };
				}
			}
			return {};
		}

		static void DestroyMeshResource(MeshResource& m) {
			Core::u16 nextGen = m.slot.generation + 1;
			if(nextGen == 0) nextGen = 1;

			Render_DestroyBuffer(m.vertexBuffer);
			m.vertexBuffer = {};

			Render_DestroyBuffer(m.indexBuffer);
			m.indexBuffer = {};

			m = {};
			m.slot.generation = nextGen;
		}

		static void DestroyAllMeshes() {
			for(Core::u32 i = 1; i < kMaxMeshes; ++i) {
				if(g_render.meshes[i].slot.alive)
					DestroyMeshResource(g_render.meshes[i]);
			}
		}

		/// Sampler Helpers

		static SamplerResource* GetSamplerResource(SamplerHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Sampler))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxSamplers)
				return nullptr;

			SamplerResource& s = g_render.samplers[index];

			if(!s.slot.alive)
				return nullptr;

			if(s.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &s;
		}

		static SamplerHandle AllocSamplerHandle() {
			for(Core::u32 i = 1; i < kMaxSamplers; ++i) {
				SamplerResource& s = g_render.samplers[i];

				if(!s.slot.alive) {
					const Core::u16 gen = s.slot.generation ? s.slot.generation : 1;
					s = {};
					s.slot.alive = true;
					s.slot.generation = gen;
					return SamplerHandle{MakeRenderHandleValue(RenderHandleType::Sampler, RenderHandleSubType::None, gen, i)};
				}
			}
			return {};
		}

		static void DestroySamplerResource(SamplerResource& s) {
			const Core::u16 nextGen = static_cast<Core::u16>(s.slot.generation + 1);
			const Core::u16 safeNextGen = nextGen == 0 ? 1 : nextGen;

			// v1 note:
			// The descriptor slot itself is not recycled yet.
			// The handle is invalidated by generation bump.
			s = {};
			s.slot.generation = safeNextGen;
		}

		static void DestroyAllSamplers() {
			for(Core::u32 i = 1; i < kMaxSamplers; ++i) {
				if(g_render.samplers[i].slot.alive)
					DestroySamplerResource(g_render.samplers[i]);
			}

			g_render.defaultLinearWrapSampler = {};
		}

		static D3D12_TEXTURE_ADDRESS_MODE ToD3D12AddressMode(TextureAddressMode mode) {
			switch(mode) {
				case TextureAddressMode::Wrap:
					return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
				case TextureAddressMode::Mirror:
					return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
				case TextureAddressMode::Clamp:
					return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
				case TextureAddressMode::Border:
					return D3D12_TEXTURE_ADDRESS_MODE_BORDER;
				default:
					return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
			}
		}

		static D3D12_FILTER ToD3D12Filter(const SamplerDesc& desc) {
			const bool minLinear = desc.minFilter == TextureFilter::Linear;
			const bool magLinear = desc.magFilter == TextureFilter::Linear;
			const bool mipLinear = desc.mipFilter == TextureFilter::Linear;

			if(desc.maxAnisotropy > 1) {
				return desc.comparisonEnabled
					? D3D12_FILTER_COMPARISON_ANISOTROPIC
					: D3D12_FILTER_ANISOTROPIC;
			}

			if(desc.comparisonEnabled) {
				if(!minLinear && !magLinear && !mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_MAG_MIP_POINT;
				if(!minLinear && !magLinear && mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_MAG_POINT_MIP_LINEAR;
				if(!minLinear && magLinear && !mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_POINT_MAG_LINEAR_MIP_POINT;
				if(!minLinear && magLinear && mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_POINT_MAG_MIP_LINEAR;
				if(minLinear && !magLinear && !mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_LINEAR_MAG_MIP_POINT;
				if(minLinear && !magLinear && mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
				if(minLinear && magLinear && !mipLinear)
					return D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;

				return D3D12_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR;
			}

			if(!minLinear && !magLinear && !mipLinear)
				return D3D12_FILTER_MIN_MAG_MIP_POINT;
			if(!minLinear && !magLinear && mipLinear)
				return D3D12_FILTER_MIN_MAG_POINT_MIP_LINEAR;
			if(!minLinear && magLinear && !mipLinear)
				return D3D12_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT;
			if(!minLinear && magLinear && mipLinear)
				return D3D12_FILTER_MIN_POINT_MAG_MIP_LINEAR;
			if(minLinear && !magLinear && !mipLinear)
				return D3D12_FILTER_MIN_LINEAR_MAG_MIP_POINT;
			if(minLinear && !magLinear && mipLinear)
				return D3D12_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
			if(minLinear && magLinear && !mipLinear)
				return D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;

			return D3D12_FILTER_MIN_MAG_MIP_LINEAR;
		}

		/// Texture Helpers

		static TextureResource* GetTextureResource(TextureHandle h) {
			if(!IsRenderHandleType(h, RenderHandleType::Texture))
				return nullptr;

			const Core::u32 index = GetRenderHandleIndex(h.value);
			if(index == 0 || index >= kMaxTextures)
				return nullptr;

			TextureResource& t = g_render.textures[index];

			if(!t.slot.alive)
				return nullptr;

			if(t.slot.generation != GetRenderHandleGeneration(h.value))
				return nullptr;

			return &t;
		}

		static TextureHandle AllocTextureHandle() {
			for(Core::u32 i = 1; i < kMaxTextures; ++i) {
				TextureResource& t = g_render.textures[i];

				if(!t.slot.alive) {
					const Core::u16 gen = t.slot.generation ? t.slot.generation : 1;

					t = {};
					t.slot.alive = true;
					t.slot.generation = gen;

					return TextureHandle{
						MakeRenderHandleValue(
							RenderHandleType::Texture,
							RenderHandleSubType::None,
							gen,
							i)
					};
				}
			}

			return {};
		}

		static void DestroyTextureResource(TextureResource& t) {
			const Core::u16 nextGen = static_cast<Core::u16>(t.slot.generation + 1);
			const Core::u16 safeNextGen = nextGen == 0 ? 1 : nextGen;

			SafeRelease(t.resource);

			// v1: SRV descriptor slot is not recycled yet.
			t = {};
			t.slot.generation = safeNextGen;
		}

		static void DestroyAllTextures() {
			for(Core::u32 i = 1; i < kMaxTextures; ++i) {
				if(g_render.textures[i].slot.alive)
					DestroyTextureResource(g_render.textures[i]);
			}

			g_render.defaultWhiteTexture = {};
			g_render.defaultBlackTexture = {};
			g_render.defaultFlatNormalTexture = {};
			g_render.defaultMetallicRoughnessTexture = {};
		}

		static Core::u32 BytesPerPixel(TextureFormat fmt) {
			switch(fmt) {
				case TextureFormat::RGBA8_UNORM:
				case TextureFormat::BGRA8_UNORM:
					return 4;

				case TextureFormat::RGBA16_FLOAT:
					return 8;

				default:
					return 0;
			}
		}

		///
		
		static void WaitForFenceValue(Core::u64 value) {
			CORE_ASSERT(g_render.frameFence);
			CORE_ASSERT(g_render.fenceEvent);

			if(g_render.frameFence->GetCompletedValue() >= value)
				return;

			g_render.frameFence->SetEventOnCompletion(value, g_render.fenceEvent);
			WaitForSingleObject(g_render.fenceEvent, INFINITE);
		}

		static void WaitForCurrentFrame() {
			CORE_ASSERT(g_render.frameIndex < g_render.backBufferCount);

			FrameContext& frame = g_render.frames[g_render.frameIndex];
			if(frame.fenceValue != 0)
				WaitForFenceValue(frame.fenceValue);
		}

		static void WaitForGPUIdle() {
			CORE_ASSERT(g_render.cmdQueue);
			CORE_ASSERT(g_render.frameFence);

			const Core::u64 value = g_render.nextFenceValue++;
			g_render.cmdQueue->Signal(g_render.frameFence, value);
			WaitForFenceValue(value);
		}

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
			CORE_ASSERT(g_render.factory);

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
					CORE_LOG_INFO("[Render/D3D12] Adapter selected");
					return true;
				}

				adapter->Release();
			}

			CORE_LOG_ERROR("[Render/D3D12] Failed to find suitable hardware adapter");
			return false;
		}

		static bool CreateDevice() {
			CORE_ASSERT(g_render.adapter);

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
			CORE_ASSERT(g_render.factory);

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
				CORE_LOG_ERROR("[Render/D3D12] CreateSwapChainForHwnd failed (hr=0x%08X)", (Core::u32)hr);
				return false;
			}

			const HRESULT qiHr = swapchain1->QueryInterface(IID_PPV_ARGS(&g_render.swapchain));
			swapchain1->Release();

			if(FAILED(qiHr)) {
				CORE_LOG_ERROR("[Render/D3D12] Swapchain QueryInterface failed (hr=0x%08X)", (Core::u32)qiHr);
				return false;
			}

			g_render.frameIndex = g_render.swapchain->GetCurrentBackBufferIndex();
			return true;
		}

		static bool CreateRTVHeap() {
			return CreateDescriptorHeap(
				&g_render.rtvHeap,
				D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
				kMaxRTVDescriptors,
				false,
				"RTVHeap");
		}

		static bool CreateDSVHeap() {
			return CreateDescriptorHeap(
				&g_render.dsvHeap,
				D3D12_DESCRIPTOR_HEAP_TYPE_DSV,
				kMaxDSVDescriptors,
				false,
				"DSVHeap");
		}

		static bool CreateCBVSRVUAVHeap() {
			return CreateDescriptorHeap(
				&g_render.cbvSrvUavHeap,
				D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
				kMaxCBVSRVUAVDescriptors,
				true,
				"CBVSRVUAVHeap");
		}

		static bool CreateSamplerHeap() {
			return CreateDescriptorHeap(
				&g_render.samplerHeap,
				D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER,
				kMaxSamplerDescriptors,
				true,
				"SamplerHeap");
		}

		static bool CreateBackBuffers() {
			CORE_ASSERT(g_render.device);

			for(Core::u32 i = 0; i < g_render.backBufferCount; ++i) {
				FrameContext& frame = g_render.frames[i];
				DX12_TRY(g_render.swapchain->GetBuffer(i, IID_PPV_ARGS(&frame.backBuffer)));
				frame.rtv = AllocDescriptor(g_render.rtvHeap);
				g_render.device->CreateRenderTargetView(frame.backBuffer, nullptr, frame.rtv.cpu);
			}

			return true;
		}

		static bool CreateDepthBuffer() {
			CORE_ASSERT(g_render.device);
			CORE_ASSERT(g_render.width > 0);
			CORE_ASSERT(g_render.height > 0);
			CORE_ASSERT(g_render.depthBuffer == nullptr);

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

			g_render.depthDSV = AllocDescriptor(g_render.dsvHeap);

			g_render.device->CreateDepthStencilView(
				g_render.depthBuffer,
				&dsvDesc,
				g_render.depthDSV.cpu);

			return true;
		}

		static void DestroyBackBuffers() {
			for(Core::u32 i = 0; i < g_render.backBufferCount; ++i)
				SafeRelease(g_render.frames[i].backBuffer);
		}

		static void DestroyDepthBuffer() {
			SafeRelease(g_render.depthBuffer);
		}

		static bool CreateCommandObjects() {
			for(Core::u32 i = 0; i < g_render.backBufferCount; ++i) {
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
				CORE_LOG_ERROR("[Render/D3D12] CreateEventA failed");
				return false;
			}

			return true;
		}
		
		static bool CreateDefaultPipelineLayouts() {
			PipelineBindingDesc bindings[5] = {};
			PipelineLayoutDesc desc = MakeDefaultGraphicsPipelineLayoutDesc(bindings, CORE_ARRAY_COUNT(bindings));

			g_render.defaultGraphicsPipelineLayout = Render_CreatePipelineLayout(desc);

			if(g_render.defaultGraphicsPipelineLayout.value == 0) {
				CORE_LOG_ERROR("[Render] Failed to create default graphics pipeline layout");
				return false;
			}

			return true;
		}

		static bool CreateDefaultSamplers() {
			g_render.defaultLinearWrapSampler =
				Render_CreateSampler(MakeLinearWrapSamplerDesc("DefaultLinearWrapSampler"));

			if(g_render.defaultLinearWrapSampler.value == 0) {
				CORE_LOG_ERROR("[Render] Failed to create default linear wrap sampler");
				return false;
			}

			return true;
		}

		static bool CreateDefaultTextures()   {
			const Core::u8 whitePixel[4] = { 255, 255, 255, 255 };
			const Core::u8 blackPixel[4] = { 0, 0, 0, 255 };
			const Core::u8 flatNormalPixel[4] = { 128, 128, 255, 255 };
			const Core::u8 metallicRoughnessPixel[4] = { 255, 255, 0, 255 };
			

			auto CreateDefaultTexture = [](const void* data, Core::u32 size, const char* name) -> TextureHandle {
				TextureDesc desc = MakeTexture2DDesc(1, 1, TextureFormat::RGBA8_UNORM, data, size, name);
				return Render_CreateTexture2D(desc);
			};

			g_render.defaultWhiteTexture = CreateDefaultTexture(whitePixel, sizeof(whitePixel), "DefaultWhiteTexture");

			g_render.defaultBlackTexture = CreateDefaultTexture(blackPixel, sizeof(blackPixel), "DefaultBlackTexture");

			g_render.defaultFlatNormalTexture = CreateDefaultTexture(flatNormalPixel, sizeof(flatNormalPixel), "DefaultFlatNormalTexture");

			g_render.defaultMetallicRoughnessTexture = CreateDefaultTexture(metallicRoughnessPixel, sizeof(metallicRoughnessPixel), "DefaultMetallicRoughnessTexture");

			if(g_render.defaultWhiteTexture.value == 0 ||
				g_render.defaultBlackTexture.value == 0 ||
				g_render.defaultFlatNormalTexture.value == 0 ||
				g_render.defaultMetallicRoughnessTexture.value == 0) {
				CORE_LOG_ERROR("[Render] Failed to create one or more default textures");
				return false;
			}

			return true;
		}

		//////////////////////////////

		static bool UploadTexture2DData(ID3D12Resource* dst, Core::u32 width, Core::u32 height, TextureFormat format, const void* data, Core::u64 dataSize) {
			CORE_ASSERT(dst);
			CORE_ASSERT(data);
			CORE_ASSERT(width > 0);
			CORE_ASSERT(height > 0);

			const DXGI_FORMAT dxgiFormat = ToDXGIFormat(format);
			const Core::u32 bpp = BytesPerPixel(format);

			if(dxgiFormat == DXGI_FORMAT_UNKNOWN || bpp == 0) {
				CORE_LOG_ERROR("[Render/D3D12] UploadTexture2DData failed: unsupported format");
				return false;
			}

			const Core::u64 rowPitch = static_cast<Core::u64>(width) * bpp;
			const Core::u64 expectedSize = rowPitch * height;

			if(dataSize < expectedSize) {
				CORE_LOG_ERROR("[Render/D3D12] UploadTexture2DData failed: initial data too small");
				return false;
			}

			D3D12_RESOURCE_DESC texDesc = dst->GetDesc();

			D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout = {};
			UINT numRows = 0;
			UINT64 rowSizeInBytes = 0;
			UINT64 uploadSize = 0;

			g_render.device->GetCopyableFootprints(&texDesc, 0, 1, 0, &layout, &numRows, &rowSizeInBytes, &uploadSize);

			D3D12_HEAP_PROPERTIES uploadHeapProps = {};
			uploadHeapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
			uploadHeapProps.CreationNodeMask = 1;
			uploadHeapProps.VisibleNodeMask = 1;

			D3D12_RESOURCE_DESC uploadDesc = {};
			uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			uploadDesc.Width = uploadSize;
			uploadDesc.Height = 1;
			uploadDesc.DepthOrArraySize = 1;
			uploadDesc.MipLevels = 1;
			uploadDesc.Format = DXGI_FORMAT_UNKNOWN;
			uploadDesc.SampleDesc.Count = 1;
			uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

			ID3D12Resource* upload = nullptr;

			const HRESULT createHr = g_render.device->CreateCommittedResource(
				&uploadHeapProps,
				D3D12_HEAP_FLAG_NONE,
				&uploadDesc,
				D3D12_RESOURCE_STATE_GENERIC_READ,
				nullptr,
				IID_PPV_ARGS(&upload));

			if(FAILED(createHr)) {
				DX12_LOG_FAILURE("CreateCommittedResource(TextureUpload)", createHr);
				return false;
			}

			Core::u8* mapped = nullptr;
			D3D12_RANGE readRange = { 0, 0 };

			const HRESULT mapHr = upload->Map(0, &readRange, reinterpret_cast<void**>(&mapped));
			if(FAILED(mapHr)) {
				DX12_LOG_FAILURE("Map(TextureUpload)", mapHr);
				SafeRelease(upload);
				return false;
			}

			const Core::u8* src = static_cast<const Core::u8*>(data);
			Core::u8* dstBytes = mapped + layout.Offset;

			for(Core::u32 y = 0; y < height; ++y) {
				std::memcpy(
					dstBytes + static_cast<Core::u64>(y) * layout.Footprint.RowPitch,
					src + static_cast<Core::u64>(y) * rowPitch,
					static_cast<size_t>(rowPitch));
			}

			upload->Unmap(0, nullptr);

			FrameContext& frame = g_render.frames[g_render.frameIndex];

			WaitForCurrentFrame();

			DX12_CHECK(frame.cmdAllocator->Reset());
			DX12_CHECK(g_render.cmdList->Reset(frame.cmdAllocator, nullptr));

			D3D12_TEXTURE_COPY_LOCATION srcLoc = {};
			srcLoc.pResource = upload;
			srcLoc.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			srcLoc.PlacedFootprint = layout;

			D3D12_TEXTURE_COPY_LOCATION dstLoc = {};
			dstLoc.pResource = dst;
			dstLoc.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			dstLoc.SubresourceIndex = 0;

			D3D12_RESOURCE_BARRIER toCopyDest = {};
			toCopyDest.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			toCopyDest.Transition.pResource = dst;
			toCopyDest.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			toCopyDest.Transition.StateBefore = D3D12_RESOURCE_STATE_COMMON;
			toCopyDest.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;

			g_render.cmdList->ResourceBarrier(1, &toCopyDest);
			g_render.cmdList->CopyTextureRegion(&dstLoc, 0, 0, 0, &srcLoc, nullptr);

			D3D12_RESOURCE_BARRIER toShaderRead = {};
			toShaderRead.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			toShaderRead.Transition.pResource = dst;
			toShaderRead.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			toShaderRead.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
			toShaderRead.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

			g_render.cmdList->ResourceBarrier(1, &toShaderRead);

			DX12_CHECK(g_render.cmdList->Close());

			ID3D12CommandList* lists[] = { g_render.cmdList };
			g_render.cmdQueue->ExecuteCommandLists(1, lists);

			const Core::u64 signalValue = g_render.nextFenceValue++;
			DX12_CHECK(g_render.cmdQueue->Signal(g_render.frameFence, signalValue));
			WaitForFenceValue(signalValue);

			SafeRelease(upload);
			return true;
		}

		static bool UploadGPUReadOnlyBufferData(ID3D12Resource* dstResource, const void* data, Core::u64 size) {
			CORE_ASSERT(dstResource);
			CORE_ASSERT(data);
			CORE_ASSERT(size > 0);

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

			const Core::u64 signalValue = g_render.nextFenceValue++;
			DX12_CHECK(g_render.cmdQueue->Signal(g_render.frameFence, signalValue));
			WaitForFenceValue(signalValue);

			SafeRelease(uploadResource);
			return true;
		}

		static ID3D12Resource* GetCurrentBackBuffer() {
			CORE_ASSERT(g_render.frameIndex < g_render.backBufferCount);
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
			return g_render.frames[g_render.frameIndex].rtv.cpu;
		}

		static D3D12_CPU_DESCRIPTOR_HANDLE GetDepthDSV() {
			return g_render.depthDSV.cpu;
		}

		static void ResetDescriptorHeapLinear(DescriptorHeap& heap) {
			heap.used = 0;
		}

		static Descriptor AllocDescriptorBlock(DescriptorHeap& heap, Core::u32 count) {
			CORE_ASSERT(heap.heap);
			CORE_ASSERT(count > 0);
			CORE_ASSERT(heap.used + count <= heap.capacity);

			const Core::u32 startIndex = heap.used;
			heap.used += count;

			Descriptor d = {};
			d.index = startIndex;
			d.cpu.ptr = heap.cpuStart.ptr +
				(static_cast<SIZE_T>(startIndex) * heap.descriptorSize);

			if(heap.shaderVisible) {
				d.gpu.ptr = heap.gpuStart.ptr +
					(static_cast<UINT64>(startIndex) * heap.descriptorSize);
			}

			return d;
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
		CORE_ASSERT(m);

		BufferResource* vb = GetBufferResource(m->vertexBuffer);
		CORE_ASSERT(vb);

		D3D12_VERTEX_BUFFER_VIEW vbView = {};
		vbView.BufferLocation = vb->gpuAddress;
		vbView.SizeInBytes = static_cast<UINT>(vb->size);
		vbView.StrideInBytes = m->vertexStride;

		g_render.cmdList->IASetPrimitiveTopology(ToD3DPrimitiveTopology(m->topology));
		g_render.cmdList->IASetVertexBuffers(0, 1, &vbView);

		if(GetRenderHandleIndex(m->indexBuffer.value) != 0) {
			BufferResource* ib = GetBufferResource(m->indexBuffer);
			CORE_ASSERT(ib);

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

	static bool SameUniformBinding(const UniformBinding& a, const UniformBinding& b) {
		return a.handle.value == b.handle.value && a.offset == b.offset;
	}

	static Core::u64 MakeDrawSortKey(const DrawItem& item) {
		MaterialResource* mat = GetMaterialResource(item.material);
		if(!mat)
			return 0;

		const Core::u64 pipelineIndex = static_cast<Core::u64>(GetRenderHandleIndex(mat->pipeline.value));
		const Core::u64 materialIndex = static_cast<Core::u64>(GetRenderHandleIndex(item.material.value));
		const Core::u64 meshIndex = static_cast<Core::u64>(GetRenderHandleIndex(item.mesh.value));

		// 16 bits each for now:
		// pipeline -> material -> mesh
		return (pipelineIndex << 48) | (materialIndex << 32) | meshIndex;
	}

	static void ExecuteRenderQueue() {
		PipelineHandle boundPipeline = {};
		UniformBinding boundPassUniform = {};
		UniformBinding boundObjectUniform = {};
		MaterialHandle boundMaterial = {};
		UniformBinding boundMaterialUniform = {};

		Core::IntroSort(g_render.drawItems, g_render.drawItemCount);

		for(Core::u32 i = 0; i < g_render.drawItemCount; ++i) {
			const DrawItem& item = g_render.drawItems[i];

			MaterialResource* mat = GetMaterialResource(item.material);
			CORE_ASSERT(mat);

			PipelineResource* p = GetPipelineResource(mat->pipeline);
			CORE_ASSERT(p);

			PipelineLayoutResource* layout = GetPipelineLayoutResource(p->layout);
			CORE_ASSERT(layout && layout->rootSig);

			BufferResource* passBuffer = nullptr;
			BufferResource* objectBuffer = nullptr;

			if(layout->passUniformRootIndex != kInvalidRootIndex) {
				if(item.passUniforms.handle.value == 0) {
					CORE_LOG_ERROR("[Render] ExecuteRenderQueue skipped draw: missing pass uniforms");
					continue;
				}

				CORE_ASSERT(IsRenderHandleType(item.passUniforms.handle, RenderHandleType::Buffer));
				CORE_ASSERT(IsRenderHandleSubType(item.passUniforms.handle, RenderHandleSubType::ConstantBuffer));
				CORE_ASSERT((item.passUniforms.offset % 256) == 0);

				passBuffer = GetBufferResource(item.passUniforms.handle);
				CORE_ASSERT(passBuffer);
			}

			if(layout->objectUniformRootIndex != kInvalidRootIndex) {
				if(item.objectUniforms.handle.value == 0) {
					CORE_LOG_ERROR("[Render] ExecuteRenderQueue skipped draw: missing object uniforms");
					continue;
				}

				CORE_ASSERT(IsRenderHandleType(item.objectUniforms.handle, RenderHandleType::Buffer));
				CORE_ASSERT(IsRenderHandleSubType(item.objectUniforms.handle, RenderHandleSubType::ConstantBuffer));
				CORE_ASSERT((item.objectUniforms.offset % 256) == 0);

				objectBuffer = GetBufferResource(item.objectUniforms.handle);
				CORE_ASSERT(objectBuffer);
			}

			if(boundPipeline.value != mat->pipeline.value) {
				g_render.cmdList->SetGraphicsRootSignature(layout->rootSig);
				g_render.cmdList->SetPipelineState(p->pso);

				boundPipeline = mat->pipeline;

				boundPassUniform = {};
				boundObjectUniform = {};
				boundMaterial = {};
				boundMaterialUniform = {};
			}

			if(layout->passUniformRootIndex != kInvalidRootIndex && !SameUniformBinding(boundPassUniform, item.passUniforms)) {
				CORE_ASSERT(passBuffer);

				g_render.cmdList->SetGraphicsRootConstantBufferView(
					layout->passUniformRootIndex,
					passBuffer->gpuAddress + item.passUniforms.offset);

				boundPassUniform = item.passUniforms;
			}

			if(layout->objectUniformRootIndex != kInvalidRootIndex && !SameUniformBinding(boundObjectUniform, item.objectUniforms)) {
				CORE_ASSERT(objectBuffer);

				g_render.cmdList->SetGraphicsRootConstantBufferView(
					layout->objectUniformRootIndex,
					objectBuffer->gpuAddress + item.objectUniforms.offset);

				boundObjectUniform = item.objectUniforms;
			}

			if(boundMaterial.value != item.material.value) {
				CORE_ASSERT(mat->materialTextureTable.gpu.ptr != 0);
				CORE_ASSERT(mat->materialSamplerTable.gpu.ptr != 0);
				
				if(layout->materialUniformRootIndex != kInvalidRootIndex) {
					CORE_ASSERT(mat->uniformBinding.handle.value != 0);
				}

				if(layout->materialUniformRootIndex != kInvalidRootIndex && !SameUniformBinding(boundMaterialUniform, mat->uniformBinding)) {
					BufferResource* materialBuffer = GetBufferResource(mat->uniformBinding.handle);

					CORE_ASSERT(materialBuffer);

					g_render.cmdList->SetGraphicsRootConstantBufferView(
						layout->materialUniformRootIndex,
						materialBuffer->gpuAddress +
						mat->uniformBinding.offset);

					boundMaterialUniform = mat->uniformBinding;
				}

				if(layout->materialTextureRootIndex != kInvalidRootIndex) {
					g_render.cmdList->SetGraphicsRootDescriptorTable(
						layout->materialTextureRootIndex,
						mat->materialTextureTable.gpu);
				}

				if(layout->materialSamplerRootIndex != kInvalidRootIndex) {
					g_render.cmdList->SetGraphicsRootDescriptorTable(
						layout->materialSamplerRootIndex,
						mat->materialSamplerTable.gpu);
				}

				boundMaterial = item.material;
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

		DestroyAllMaterials();
		DestroyAllTextures();
		DestroyAllSamplers();
		DestroyAllPipelines();
		DestroyAllPipelineLayouts();
		DestroyAllShaders();
		DestroyAllMeshes();
		DestroyAllBuffers();

		DestroyBackBuffers();
		DestroyDepthBuffer();

		for(Core::u32 i = 0; i < kMaxFramesInFlight; ++i) {
			SafeRelease(g_render.frames[i].cmdAllocator);
			g_render.frames[i].fenceValue = 0;
		}

		SafeRelease(g_render.cmdList);
		DestroyDescriptorHeap(g_render.samplerHeap);
		DestroyDescriptorHeap(g_render.cbvSrvUavHeap);
		DestroyDescriptorHeap(g_render.dsvHeap);
		DestroyDescriptorHeap(g_render.rtvHeap);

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
		CORE_LOG_INFO("[Render/D3D12] Shutdown complete");
	}

	bool Render_Init(const RenderInitDesc& desc) {

		if(!desc.windowHandle) {
			CORE_LOG_ERROR("[Render/D3D12] Render_Init failed: windowHandle is null");
			return false;
		}

		if(desc.width == 0 || desc.height == 0) {
			CORE_LOG_ERROR("[Render/D3D12] Render_Init failed: invalid size %ux%u", desc.width, desc.height);
			return false;
		}

		if(desc.backBufferCount == 0 || desc.backBufferCount > kMaxFramesInFlight) {
			CORE_LOG_ERROR("[Render/D3D12] Render_Init failed: backBufferCount=%u invalid", desc.backBufferCount);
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

		CORE_LOG_INFO(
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
		if(!CreateCBVSRVUAVHeap()) goto fail;
		if(!CreateSamplerHeap()) goto fail;
		if(!CreateDefaultSamplers()) goto fail;
		if(!CreateBackBuffers()) goto fail;
		if(!CreateDepthBuffer()) goto fail;
		if(!CreateCommandObjects()) goto fail;
		if(!CreateFence()) goto fail;
		if(!CreateDefaultPipelineLayouts()) goto fail;
		if(!CreateDefaultTextures()) goto fail;

		UpdateViewportAndScissor();

		g_render.initialized = true;
		CORE_LOG_INFO("[Render/D3D12] Init complete");
		return true;

	fail:
		Render_Shutdown();
		return false;
	}

	void Render_BeginFrame() {
		CORE_ASSERT(g_render.initialized);

		for(Core::u32 i = 1; i < kMaxBuffers; ++i) {
			BufferResource& b = g_render.buffers[i];

			if(!b.slot.alive)
				continue;

			if(b.uploadMode == BufferUploadMode::FrameArena)
				b.uploadOffset = 0;
		}

		g_render.frameIndex = g_render.swapchain->GetCurrentBackBufferIndex();
		WaitForCurrentFrame();

		FrameContext& frame = g_render.frames[g_render.frameIndex];

		// Clear Frame
		DX12_CHECK(frame.cmdAllocator->Reset());
		DX12_CHECK(g_render.cmdList->Reset(frame.cmdAllocator, nullptr));

		ID3D12DescriptorHeap* heaps[] = {
			g_render.cbvSrvUavHeap.heap,
			g_render.samplerHeap.heap
		};

		g_render.cmdList->SetDescriptorHeaps(2, heaps);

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
		CORE_ASSERT(g_render.initialized);

		FrameContext& frame = g_render.frames[g_render.frameIndex];

		ExecuteRenderQueue();

		TransitionCurrentBackBuffer(D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);

		DX12_CHECK(g_render.cmdList->Close());

		ID3D12CommandList* commandLists[] = { g_render.cmdList };
		g_render.cmdQueue->ExecuteCommandLists(1, commandLists);

		const Core::u64 signalValue = g_render.nextFenceValue++;
		DX12_CHECK(g_render.cmdQueue->Signal(g_render.frameFence, signalValue));

		frame.fenceValue = signalValue;
	}

	void Render_Present() {
		CORE_ASSERT(g_render.initialized);

		const UINT syncInterval = g_render.vsync ? 1u : 0u;
		const UINT presentFlags = (!g_render.vsync && g_render.allowTearingEnabled) ? DXGI_PRESENT_ALLOW_TEARING : 0u;

		DX12_CHECK(g_render.swapchain->Present(syncInterval, presentFlags));
	}

	void Render_Resize(Core::u32 width, Core::u32 height) {
		if(!g_render.initialized)
			return;

		if(width == 0 || height == 0)
			return;

		if(width == g_render.width && height == g_render.height)
			return;

		WaitForGPUIdle();
		DestroyBackBuffers();
		DestroyDepthBuffer();

		ResetDescriptorHeapLinear(g_render.rtvHeap);
		ResetDescriptorHeapLinear(g_render.dsvHeap);

		for(Core::u32 i = 0; i < g_render.backBufferCount; ++i)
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
		CORE_ASSERT(ok);

		ok = CreateDepthBuffer();
		CORE_ASSERT(ok);

		UpdateViewportAndScissor();

		CORE_LOG_INFO("[Render/D3D12] Resize complete: %ux%u", g_render.width, g_render.height);
	}

	Core::u32 Render_GetWidth() {
		return g_render.width;
	}

	Core::u32 Render_GetHeight() {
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
			CORE_LOG_ERROR("[Render] CreateShader failed: path or entry is null");
			return {};
		}

		if(desc.stage == ShaderStage::Unknown) {
			CORE_LOG_ERROR("[Render] CreateShader failed: stage is Unknown");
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
				CORE_LOG_ERROR("[Render] CreateShader failed: stage is Unknown");
				return {};
		}

		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateShader failed: no free shader slots");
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

	bool Render_UpdateBuffer(BufferHandle handle, const void* data, Core::u64 size, Core::u64 offset) {
		BufferResource* b = GetBufferResource(handle);
		if(!b) {
			CORE_LOG_ERROR("[Render] UpdateBuffer failed: invalid handle");
			return false;
		}

		if(!data) {
			CORE_LOG_ERROR("[Render] UpdateBuffer failed: data is null");
			return false;
		}

		if(size == 0)
			return true;

		if(offset > b->size || size > b->size - offset) {
			CORE_LOG_ERROR("[Render] UpdateBuffer failed: write out of bounds");
			return false;
		}

		if(b->memoryMode != BufferMemoryMode::CPUWrite ||
			b->cpuAccess != CPUAccessMode::Write ||
			!b->mapped) {
			CORE_LOG_ERROR("[Render] UpdateBuffer failed: buffer is not CPU writable");
			return false;
		}

		std::memcpy(static_cast<Core::u8*>(b->mapped) + offset, data, static_cast<size_t>(size));
		return true;
	}

	BufferHandle Render_CreateBuffer(const BufferDesc& desc) {
		if(desc.size == 0) {
			CORE_LOG_ERROR("[Render] CreateBuffer failed: size is 0");
			return {};
		}

		if(desc.usage == BufferUsage::Unknown) {
			CORE_LOG_ERROR("[Render] CreateBuffer failed: usage is Unknown");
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
				CORE_LOG_ERROR("[Render] CreateBuffer failed: unsupported buffer usage");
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
			CORE_LOG_ERROR("[Render] CreateBuffer failed: CPURead buffers cannot use initialData");
			return {};
		}

		BufferHandle handle = AllocBufferHandle(subtype);
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateBuffer failed: no free buffer slots");
			return {};
		}

		const Core::u32 index = GetRenderHandleIndex(handle.value);
		BufferResource& b = g_render.buffers[index];

		b.usage = desc.usage;
		b.cpuAccess = desc.cpuAccess;
		b.memoryMode = resolvedMode;
		b.uploadMode = desc.uploadMode;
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
				CORE_LOG_ERROR("[Render] CreateBuffer failed: unsupported memory mode");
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

	UniformBinding Render_UploadUniformBufferData(BufferHandle handle, const void* data, Core::u64 size) {
		if(!data || size == 0) {
			CORE_LOG_ERROR("[Render] UploadUniformData failed: invalid data or size");
			return {};
		}

		BufferResource* b = GetBufferResource(handle);
		if(!b) {
			CORE_LOG_ERROR("[Render] UploadUniformData failed: invalid buffer handle");
			return {};
		}

		if(b->usage != BufferUsage::Constant) {
			CORE_LOG_ERROR("[Render] UploadUniformData failed: buffer is not a constant/uniform buffer");
			return {};
		}

		if(b->memoryMode != BufferMemoryMode::CPUWrite || b->cpuAccess != CPUAccessMode::Write || !b->mapped) {
			CORE_LOG_ERROR("[Render] UploadUniformData failed: buffer is not CPU writable");
			return {};
		}

		if(b->uploadMode == BufferUploadMode::None) {
			CORE_LOG_ERROR("[Render] UploadUniformData failed: buffer is not an upload arena");
			return {};
		}

		const Core::u64 alignedSize = AlignUpU64(size, 256);
		const Core::u64 offset = AlignUpU64(b->uploadOffset, 256);

		if(offset > b->size || alignedSize > b->size - offset) {
			CORE_LOG_ERROR("[Render] UploadUniformData failed: buffer transient space exhausted");
			return {};
		}

		std::memcpy(static_cast<Core::u8*>(b->mapped) + offset, data, static_cast<size_t>(size));

		b->uploadOffset = offset + alignedSize;

		UniformBinding binding = {};
		binding.handle = handle;
		binding.offset = offset;
		binding.size = size;
		return binding;
	}

	void Render_ResetUniformBuffer(BufferHandle handle) {
		BufferResource* b = GetBufferResource(handle);
		if(!b)
			return;

		if(b->usage != BufferUsage::Constant) {
			CORE_LOG_ERROR("[Render] ResetUniformBuffer failed: buffer is not a uniform/constant buffer");
			return;
		}

		b->uploadOffset = 0;
	}

	/// pipeline layout

	PipelineLayoutHandle Render_CreatePipelineLayout(const PipelineLayoutDesc& desc) {
		if(!g_render.device) {
			CORE_LOG_ERROR("[Render] CreatePipelineLayout failed: device is not created");
			return {};
		}

		PipelineLayoutHandle handle = AllocPipelineLayoutHandle();
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreatePipelineLayout failed: no free layout slots");
			return {};
		}

		PipelineLayoutResource& l = g_render.pipelineLayouts[GetRenderHandleIndex(handle.value)];

		if(!CreateRootSignatureFromPipelineLayout(desc, &l.rootSig)) {
			DestroyPipelineLayoutResource(l);
			return {};
		}

		for(Core::u32 i = 0; i < desc.bindingCount; ++i) {
			const PipelineBindingDesc& b = desc.bindings[i];

			if(!ValidatePipelineBindingUsage(b)) {
				DestroyPipelineLayoutResource(l);
				return {};
			}

			switch(b.usage) {
				case PipelineBindingUsage::PassUniforms:
				{
					if(l.passUniformRootIndex != kInvalidRootIndex) {
						CORE_LOG_ERROR("[Render] Duplicate PassUniforms binding");
						DestroyPipelineLayoutResource(l);
						return {};
					}

					l.passUniformRootIndex = i;
					break;
				}

				case PipelineBindingUsage::ObjectUniforms:
				{
					if(l.objectUniformRootIndex != kInvalidRootIndex) {
						CORE_LOG_ERROR("[Render] Duplicate ObjectUniforms binding");
						DestroyPipelineLayoutResource(l);
						return {};
					}

					l.objectUniformRootIndex = i;
					break;
				}

				case PipelineBindingUsage::MaterialUniforms:
				{
					if(l.materialUniformRootIndex != kInvalidRootIndex) {
						CORE_LOG_ERROR(
							"[Render] Duplicate MaterialUniforms binding");
						DestroyPipelineLayoutResource(l);
						return {};
					}

					l.materialUniformRootIndex = i;
					break;
				}

				case PipelineBindingUsage::MaterialTexture:
				{
					if(l.materialTextureRootIndex != kInvalidRootIndex) {
						CORE_LOG_ERROR("[Render] Duplicate BaseColorTexture binding");
						DestroyPipelineLayoutResource(l);
						return {};
					}

					l.materialTextureRootIndex = i;
					break;
				}

				case PipelineBindingUsage::MaterialSampler:
				{
					if(l.materialSamplerRootIndex != kInvalidRootIndex) {
						CORE_LOG_ERROR("[Render] Duplicate BaseColorSampler binding");
						DestroyPipelineLayoutResource(l);
						return {};
					}

					l.materialSamplerRootIndex = i;
					break;
				}

				default:
					break;
			}
		}

		DX12_SET_DEBUG_NAME(l.rootSig, desc.debugName);

		return handle;
	}

	void Render_DestroyPipelineLayout(PipelineLayoutHandle handle) {
		PipelineLayoutResource* l = GetPipelineLayoutResource(handle);
		if(!l)
			return;

		DestroyPipelineLayoutResource(*l);
	}

	/// pipeline

	PipelineHandle Render_CreateGraphicsPipeline(const PipelineDesc& desc) {
		if(desc.vertexShader.value == 0 || desc.pixelShader.value == 0) {
			CORE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: invalid shader handles");
			return {};
		}

		if(!desc.vertexLayout.attributes || desc.vertexLayout.attributeCount == 0 || desc.vertexLayout.stride == 0) {
			CORE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: invalid vertex layout");
			return {};
		}

		PipelineHandle handle = AllocPipelineHandle();
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: no free pipeline slots");
			return {};
		}

		PipelineResource& p = g_render.pipelines[GetRenderHandleIndex(handle.value)];
		p.topology = desc.topology;

		ID3DBlob* vs = GetShaderBytecode(desc.vertexShader);
		ID3DBlob* ps = GetShaderBytecode(desc.pixelShader);

		PipelineLayoutHandle layoutHandle = desc.pipelineLayout.value != 0
			? desc.pipelineLayout
			: g_render.defaultGraphicsPipelineLayout;

		PipelineLayoutResource* pLayout = GetPipelineLayoutResource(layoutHandle);
		if(!pLayout || !pLayout->rootSig) {
			CORE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: invalid pipeline layout");
			DestroyPipelineResource(p);
			return {};
		}

		p.layout = layoutHandle;

		const InputLayoutBuildResult iLayout = BuildInputLayout(desc.vertexLayout);
		if(iLayout.count == 0) {
			CORE_LOG_ERROR("[Render] CreateGraphicsPipeline failed: unsupported vertex layout");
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
		pso.pRootSignature = pLayout->rootSig;
		pso.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
		pso.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
		pso.BlendState = blend;
		pso.SampleMask = UINT_MAX;
		pso.RasterizerState = raster;
		pso.DepthStencilState = depth;
		pso.InputLayout = { iLayout.elements, iLayout.count };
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

		char nameBuf[256];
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

	/// material

	MaterialHandle Render_CreateMaterial(const MaterialDesc& desc) {
		if(desc.pipeline.value == 0) {
			CORE_LOG_ERROR("[Render] CreateMaterial failed: invalid pipeline");
			return {};
		}

		PipelineResource* pipeline = GetPipelineResource(desc.pipeline);
		if(!pipeline) {
			CORE_LOG_ERROR("[Render] CreateMaterial failed: pipeline handle is stale or invalid");
			return {};
		}

		MaterialHandle handle = AllocMaterialHandle();
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateMaterial failed: no free material slots");
			return {};
		}

		MaterialResource& m = g_render.materials[GetRenderHandleIndex(handle.value)];
		m.pipeline = desc.pipeline;

		m.constants = desc.constants;
		m.uniformBuffer = desc.uniformBuffer;

		PipelineLayoutResource* layout = GetPipelineLayoutResource(pipeline->layout);
		CORE_ASSERT(layout);

		if(layout->materialUniformRootIndex != kInvalidRootIndex) {
			if(m.uniformBuffer.value == 0) {
				CORE_LOG_ERROR("[Render] CreateMaterial failed: material layout requires material uniforms, but no uniformBuffer was provided");
				DestroyMaterialResource(m);
				return {};
			}

			m.uniformBinding =
				Render_UploadUniformBufferData(
					m.uniformBuffer,
					&m.constants,
					sizeof(m.constants));

			if(m.uniformBinding.handle.value == 0) {
				CORE_LOG_ERROR("[Render] CreateMaterial failed: material uniform upload failed");
				DestroyMaterialResource(m);
				return {};
			}
		}

		for(Core::u32 i = 0; i < kMaterialTextureSlotCount; ++i) {
			if(desc.textures[i].value != 0) {
				m.textures[i] = desc.textures[i];
			}
			else {
				switch(static_cast<MaterialTextureSlot>(i)) {
					case MaterialTextureSlot::BaseColor:
						m.textures[i] = g_render.defaultWhiteTexture;
						break;

					case MaterialTextureSlot::Normal:
						m.textures[i] = g_render.defaultFlatNormalTexture;
						break;

					case MaterialTextureSlot::MetallicRoughness:
						m.textures[i] = g_render.defaultMetallicRoughnessTexture;
						break;

					case MaterialTextureSlot::Emissive:
						m.textures[i] = g_render.defaultBlackTexture;
						break;

					default:
						m.textures[i] = g_render.defaultWhiteTexture;
						break;
				}
			}

			if(desc.samplers[i].value != 0) {
				m.samplers[i] = desc.samplers[i];
			}
			else {
				m.samplers[i] = g_render.defaultLinearWrapSampler;
			}
		}

		m.materialTextureTable = AllocDescriptorBlock(g_render.cbvSrvUavHeap, kMaterialTextureSlotCount);

		for(Core::u32 i = 0; i < kMaterialTextureSlotCount; ++i) {
			TextureResource* tex = GetTextureResource(m.textures[i]);
			CORE_ASSERT(tex);

			D3D12_CPU_DESCRIPTOR_HANDLE dst = m.materialTextureTable.cpu;
			dst.ptr += static_cast<SIZE_T>(i) * g_render.cbvSrvUavHeap.descriptorSize;

			g_render.device->CopyDescriptorsSimple(
				1,
				dst,
				tex->srv.cpu,
				D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		}

		m.materialSamplerTable = AllocDescriptorBlock(g_render.samplerHeap, 1);

		SamplerResource* sampler = GetSamplerResource(m.samplers[static_cast<Core::u32>(MaterialTextureSlot::BaseColor)]);

		CORE_ASSERT(sampler);

		g_render.device->CopyDescriptorsSimple(
			1,
			m.materialSamplerTable.cpu,
			sampler->descriptor.cpu,
			D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

		return handle;
	}

	void Render_DestroyMaterial(MaterialHandle handle) {
		MaterialResource* m = GetMaterialResource(handle);
		if(!m)
			return;

		DestroyMaterialResource(*m);
	}

	/// mesh

	MeshHandle Render_CreateMesh(const MeshDesc& desc) {
		if(!desc.vertexData || desc.vertexCount == 0 || desc.vertexStride == 0) {
			CORE_LOG_ERROR("[Render] CreateMesh failed: invalid vertex data");
			return {};
		}

		if(!desc.vertexLayout.attributes || desc.vertexLayout.attributeCount == 0 || desc.vertexLayout.stride == 0) {
			CORE_LOG_ERROR("[Render] CreateMesh failed: invalid vertex layout");
			return {};
		}

		MeshHandle handle = AllocMeshHandle();
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateMesh failed: no free mesh slots");
			return {};
		}

		MeshResource& m = g_render.meshes[GetRenderHandleIndex(handle.value)];
		m.vertexCount = desc.vertexCount;
		m.indexCount = desc.indexCount;
		m.vertexStride = desc.vertexStride;
		m.indexFormat = desc.indexFormat;
		m.topology = desc.topology;
		m.vertexLayout = desc.vertexLayout;

		const Core::u64 vbSize = static_cast<Core::u64>(desc.vertexCount) * static_cast<Core::u64>(desc.vertexStride);
		m.vertexBuffer = Render_CreateBuffer(MakeVertexBufferDesc(vbSize, desc.vertexData, desc.debugName ? desc.debugName : "MeshVB"));

		if(m.vertexBuffer.value == 0) {
			CORE_LOG_ERROR("[Render] CreateMesh failed: vertex buffer creation failed");
			DestroyMeshResource(m);
			return {};
		}

		if(desc.indexData && desc.indexCount > 0) {
			Core::u32 indexStride = 0;
			switch(desc.indexFormat) {
				case IndexFormat::UInt16: indexStride = 2; break;
				case IndexFormat::UInt32: indexStride = 4; break;
				default:
					CORE_LOG_ERROR("[Render] CreateMesh failed: invalid index format");
					DestroyMeshResource(m);
					return {};
			}

			const Core::u64 ibSize = static_cast<Core::u64>(desc.indexCount) * static_cast<Core::u64>(indexStride);
			m.indexBuffer = Render_CreateBuffer(MakeIndexBufferDesc(ibSize, desc.indexData, "MeshIB"));

			if(m.indexBuffer.value == 0) {
				CORE_LOG_ERROR("[Render] CreateMesh failed: index buffer creation failed");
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

	/// sampler

	SamplerHandle Render_CreateSampler(const SamplerDesc& desc) {
		if(!g_render.device) {
			CORE_LOG_ERROR("[Render] CreateSampler failed: device is not created");
			return {};
		}

		if(!g_render.samplerHeap.heap) {
			CORE_LOG_ERROR("[Render] CreateSampler failed: sampler heap is not created");
			return {};
		}

		SamplerHandle handle = AllocSamplerHandle();
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateSampler failed: no free sampler slots");
			return {};
		}

		SamplerResource& s = g_render.samplers[GetRenderHandleIndex(handle.value)];

		D3D12_SAMPLER_DESC d3d = {};
		d3d.Filter = ToD3D12Filter(desc);
		d3d.AddressU = ToD3D12AddressMode(desc.addressU);
		d3d.AddressV = ToD3D12AddressMode(desc.addressV);
		d3d.AddressW = ToD3D12AddressMode(desc.addressW);
		d3d.MipLODBias = desc.mipLODBias;
		d3d.MaxAnisotropy = desc.maxAnisotropy > 1 ? desc.maxAnisotropy : 1;
		d3d.ComparisonFunc = desc.comparisonEnabled
			? ToD3D12ComparisonFunc(desc.comparisonOp)
			: D3D12_COMPARISON_FUNC_ALWAYS;
		d3d.BorderColor[0] = desc.borderColor[0];
		d3d.BorderColor[1] = desc.borderColor[1];
		d3d.BorderColor[2] = desc.borderColor[2];
		d3d.BorderColor[3] = desc.borderColor[3];
		d3d.MinLOD = desc.minLOD;
		d3d.MaxLOD = desc.maxLOD;

		s.descriptor = AllocDescriptor(g_render.samplerHeap);

		g_render.device->CreateSampler(
			&d3d,
			s.descriptor.cpu);

		return handle;
	}

	void Render_DestroySampler(SamplerHandle handle) {
		SamplerResource* s = GetSamplerResource(handle);
		if(!s)
			return;

		DestroySamplerResource(*s);
	}

	/// texture

	TextureHandle Render_CreateTexture2D(const TextureDesc& desc) {
		if(!g_render.device) {
			CORE_LOG_ERROR("[Render] CreateTexture2D failed: device is not created");
			return {};
		}

		if(!g_render.cbvSrvUavHeap.heap) {
			CORE_LOG_ERROR("[Render] CreateTexture2D failed: CBV/SRV/UAV heap is not created");
			return {};
		}

		if(desc.width == 0 || desc.height == 0) {
			CORE_LOG_ERROR("[Render] CreateTexture2D failed: invalid size");
			return {};
		}

		const DXGI_FORMAT dxgiFormat = ToDXGIFormat(desc.format);
		if(dxgiFormat == DXGI_FORMAT_UNKNOWN) {
			CORE_LOG_ERROR("[Render] CreateTexture2D failed: unsupported texture format");
			return {};
		}

		TextureHandle handle = AllocTextureHandle();
		if(handle.value == 0) {
			CORE_LOG_ERROR("[Render] CreateTexture2D failed: no free texture slots");
			return {};
		}

		TextureResource& t = g_render.textures[GetRenderHandleIndex(handle.value)];
		t.format = desc.format;
		t.width = desc.width;
		t.height = desc.height;
		t.mipLevels = 1;

		D3D12_HEAP_PROPERTIES heapProps = {};
		heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
		heapProps.CreationNodeMask = 1;
		heapProps.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC rd = {};
		rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		rd.Width = desc.width;
		rd.Height = desc.height;
		rd.DepthOrArraySize = 1;
		rd.MipLevels = 1;
		rd.Format = dxgiFormat;
		rd.SampleDesc.Count = 1;
		rd.SampleDesc.Quality = 0;
		rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		rd.Flags = D3D12_RESOURCE_FLAG_NONE;

		const D3D12_RESOURCE_STATES initialState = desc.initialData
			? D3D12_RESOURCE_STATE_COMMON
			: D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;

		const HRESULT hr = g_render.device->CreateCommittedResource(
			&heapProps,
			D3D12_HEAP_FLAG_NONE,
			&rd,
			initialState,
			nullptr,
			IID_PPV_ARGS(&t.resource));

		if(FAILED(hr)) {
			DX12_LOG_FAILURE("CreateCommittedResource(Texture2D)", hr);
			DestroyTextureResource(t);
			return {};
		}

		DX12_SET_DEBUG_NAME(t.resource, desc.debugName);

		if(desc.initialData) {
			if(desc.initialDataSize == 0) {
				CORE_LOG_ERROR("[Render] CreateTexture2D failed: initialData provided with size 0");
				DestroyTextureResource(t);
				return {};
			}

			if(!UploadTexture2DData(
				t.resource,
				desc.width,
				desc.height,
				desc.format,
				desc.initialData,
				desc.initialDataSize)) {
				DestroyTextureResource(t);
				return {};
			}
		}

		t.srv = AllocDescriptor(g_render.cbvSrvUavHeap);

		D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
		srv.Format = dxgiFormat;
		srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv.Texture2D.MostDetailedMip = 0;
		srv.Texture2D.MipLevels = 1;
		srv.Texture2D.PlaneSlice = 0;
		srv.Texture2D.ResourceMinLODClamp = 0.0f;

		g_render.device->CreateShaderResourceView(
			t.resource,
			&srv,
			t.srv.cpu);

		return handle;
	}

	void Render_DestroyTexture(TextureHandle handle) {
		TextureResource* t = GetTextureResource(handle);
		if(!t)
			return;

		DestroyTextureResource(*t);
	}

	TextureHandle Render_GetDefaultWhiteTexture() {
		return g_render.defaultWhiteTexture;
	}

	TextureHandle Render_GetDefaultBlackTexture() {
		return g_render.defaultBlackTexture;
	}

	TextureHandle Render_GetDefaultFlatNormalTexture() {
		return g_render.defaultFlatNormalTexture;
	}

	TextureHandle Render_GetDefaultMetallicRoughnessTexture() {
		return g_render.defaultMetallicRoughnessTexture;
	}

	/// 

	void Render_Submit(const DrawItem& item) {
		if(g_render.drawItemCount >= kMaxDrawItems) {
			CORE_LOG_ERROR("[Render] Submit failed: draw queue full");
			return;
		}

		if(item.mesh.value == 0 || item.material.value == 0) {
			CORE_LOG_ERROR("[Render] Submit failed: invalid mesh or material");
			return;
		}

		DrawItem queued = item;

		if(queued.sortKey == 0)
			queued.sortKey = MakeDrawSortKey(queued);

		g_render.drawItems[g_render.drawItemCount++] = queued;
	}

}



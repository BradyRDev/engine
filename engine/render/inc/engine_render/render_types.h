#ifndef ENGINE_RENDER_TYPES_H_
#define ENGINE_RENDER_TYPES_H_

#include <core/types.h>
#include <core/math_types.h>
#include <engine_render/render_handles.h>
#include <engine_render/render_states.h>

namespace ENGINE {

	struct RenderInitDesc {
		void* windowHandle = nullptr;
		Core::u32 width = 0;
		Core::u32 height = 0;
		Core::u32 backBufferCount = 3;
		bool enableDebug = false;
		bool vsync = true;
		bool allowTearing = true;
	};

	// ---------------------------------------------------------------------
	// Texture
	// ---------------------------------------------------------------------

	enum class TextureFormat : Core::u16 {
		Unknown = 0,
		RGBA8_UNORM,
		BGRA8_UNORM,
		RGBA16_FLOAT,
		D24_UNORM_S8_UINT,
		D32_FLOAT
	};

	struct TextureDesc {
		Core::u32 width = 0;
		Core::u32 height = 0;
		TextureFormat format = TextureFormat::RGBA8_UNORM;

		const void* initialData = nullptr;
		Core::u64 initialDataSize = 0;

		const char* debugName = nullptr;
	};

	inline TextureDesc MakeTexture2DDesc(Core::u32 width, Core::u32 height, TextureFormat format, const void* initialData, Core::u64 initialDataSize, const char* debugName = nullptr) {
		TextureDesc d = {};
		d.width = width;
		d.height = height;
		d.format = format;
		d.initialData = initialData;
		d.initialDataSize = initialDataSize;
		d.debugName = debugName;
		return d;
	}

	// ---------------------------------------------------------------------
	// Input Layout
	// ---------------------------------------------------------------------

	enum class IndexFormat : Core::u8 {
		Unknown = 0,
		UInt16,
		UInt32
	};

	enum class VertexSemantic : Core::u8 {
		Unknown = 0,
		Position,
		Normal,
		Tangent,
		Bitangent,
		Color,
		TexCoord,
		JointIndices,
		JointWeights
	};

	enum class VertexElementFormat : Core::u8 {
		Unknown = 0,

		Float1,
		Float2,
		Float3,
		Float4,

		UInt8x4,
		UInt16x2,
		UInt16x4,
		UInt32x1,
		UInt32x2,
		UInt32x3,
		UInt32x4
	};

	enum class VertexInputRate : Core::u8 {
		PerVertex = 0,
		PerInstance
	};

	struct VertexAttributeDesc {
		VertexSemantic semantic = VertexSemantic::Unknown;
		Core::u8 semanticIndex = 0;
		VertexElementFormat format = VertexElementFormat::Unknown;
		Core::u16 offset = 0;
		Core::u8 inputSlot = 0;
		VertexInputRate inputRate = VertexInputRate::PerVertex;
	};

	struct VertexLayoutDesc {
		const VertexAttributeDesc* attributes = nullptr;
		Core::u32 attributeCount = 0;
		Core::u32 stride = 0;
	};

	// ---------------------------------------------------------------------
	// Mesh
	// ---------------------------------------------------------------------

	enum class PrimitiveTopology : Core::u8 {
		Unknown = 0,
		TriangleList,
		TriangleStrip,
		LineList,
		LineStrip
	};

	struct MeshDesc {
		const void* vertexData = nullptr;
		Core::u32 vertexCount = 0;
		Core::u32 vertexStride = 0;
		VertexLayoutDesc vertexLayout = {};

		const void* indexData = nullptr;
		Core::u32 indexCount = 0;
		IndexFormat indexFormat = IndexFormat::Unknown;

		PrimitiveTopology topology = PrimitiveTopology::TriangleList;

		const char* debugName = nullptr;
	};

	// ---------------------------------------------------------------------
	// Shaders
	// ---------------------------------------------------------------------

	enum class ShaderStage : Core::u8 {
		Unknown = 0,
		Vertex,
		Pixel,
		Geometry,
		Hull,
		Domain,
		Compute
	};

	struct ShaderDesc {
		const char* path = nullptr;
		const char* entry = nullptr;
		ShaderStage stage = ShaderStage::Unknown;
		const char* debugName = nullptr;
	};

	// ---------------------------------------------------------------------
	// Buffers
	// ---------------------------------------------------------------------

	enum class BufferUsage : Core::u8 {
		Unknown = 0,
		Vertex,
		Index,
		Constant,
		Upload
	};

	enum class CPUAccessMode : Core::u8 {
		None = 0,
		Read,
		Write,
		ReadWrite
	};

	enum class BufferMemoryMode : Core::u8 {
		Auto = 0,
		GPUOnly,
		CPUWrite,
		CPURead
	};

	enum class BufferUploadMode {
		None = 0,
		FrameArena,
		PersistentArena
	};

	struct BufferDesc {
		Core::u64 size = 0;
		BufferUsage usage = BufferUsage::Unknown;
		CPUAccessMode cpuAccess = CPUAccessMode::None;
		BufferMemoryMode memoryMode = BufferMemoryMode::Auto;
		BufferUploadMode uploadMode = BufferUploadMode::None;
		const void* initialData = nullptr;
		const char* debugName = nullptr;
	};

	struct UniformBinding {
		BufferHandle handle = {};
		Core::u64 offset = 0;
		Core::u64 size = 0;
	};

	inline BufferDesc MakeVertexBufferDesc(Core::u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Vertex;
		d.cpuAccess = CPUAccessMode::None;
		d.memoryMode = BufferMemoryMode::GPUOnly;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	inline BufferDesc MakeIndexBufferDesc(Core::u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Index;
		d.cpuAccess = CPUAccessMode::Write;
		d.memoryMode = BufferMemoryMode::GPUOnly;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	inline BufferDesc MakeConstantBufferDesc(Core::u64 size, const void* initialData = nullptr, const char* debugName = nullptr, BufferUploadMode uploadMode = BufferUploadMode::FrameArena) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Constant;
		d.cpuAccess = CPUAccessMode::Write;
		d.memoryMode = BufferMemoryMode::CPUWrite;
		d.uploadMode = uploadMode;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	inline BufferDesc MakeUploadBufferDesc(Core::u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Upload;
		d.cpuAccess = CPUAccessMode::Write;
		d.memoryMode = BufferMemoryMode::CPUWrite;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	// ---------------------------------------------------------------------
	// Material
	// ---------------------------------------------------------------------

	enum class MaterialTextureSlot : Core::u8 {
		BaseColor = 0,
		Normal = 1,
		MetallicRoughness = 2,
		Emissive = 3,

		Count
	};

	static constexpr Core::u32 kMaterialTextureSlotCount = static_cast<Core::u32>(MaterialTextureSlot::Count);

	struct MaterialConstants {
		Core::Float4 baseColorFactor = { 1.0f, 1.0f, 1.0f, 1.0f };
		Core::Float4 emissiveFactor = { 0.0f, 0.0f, 0.0f, 1.0f };

		Core::f32 metallicFactor = 1.0f;
		Core::f32 roughnessFactor = 1.0f;

		Core::f32 padding[2] = {};
	};

	struct MaterialDesc {
		PipelineHandle pipeline = {};

		TextureHandle textures[kMaterialTextureSlotCount] = {};
		SamplerHandle samplers[kMaterialTextureSlotCount] = {};

		MaterialConstants constants = {};
		BufferHandle uniformBuffer = {};

		const char* debugName = nullptr;
	};

	inline void SetMaterialTexture(MaterialDesc& desc, MaterialTextureSlot slot, TextureHandle texture, SamplerHandle sampler = {}) {
		const Core::u32 index = static_cast<Core::u32>(slot);
		desc.textures[index] = texture;
		desc.samplers[index] = sampler;
	}

	// ---------------------------------------------------------------------
	// Pipeline
	// ---------------------------------------------------------------------

	enum class PipelineBinding : Core::u8 {
		UniformBuffer,
		Texture,
		Sampler,
		StorageBuffer,
		PushConstants
	};

	enum class PipelineBindingAccess : Core::u8 {
		ReadOnly,
		ReadWrite
	};

	enum class PipelineBindingUsage : Core::u8 {
		Unknown = 0,
		PassUniforms,
		ObjectUniforms,
		
		MaterialUniforms,
		MaterialTexture,
		MaterialSampler,
	};

	enum class ShaderVisibility : Core::u8 {
		All,
		Vertex,
		Pixel,
		Compute
	};

	struct PipelineBindingDesc {
		PipelineBinding kind = PipelineBinding::UniformBuffer;
		PipelineBindingAccess access = PipelineBindingAccess::ReadOnly;
		PipelineBindingUsage usage = PipelineBindingUsage::Unknown;

		Core::u32 shaderRegister = 0;
		Core::u32 registerSpace = 0;

		Core::u32 descriptorCount = 1; // textures/samplers/storage buffers
		Core::u32 constantCount32 = 0; // push constants only

		ShaderVisibility visibility = ShaderVisibility::All;
	};

	struct PipelineLayoutDesc {
		const PipelineBindingDesc* bindings = nullptr;
		Core::u32 bindingCount = 0;

		const char* debugName = nullptr;
	};

	struct PipelineDesc {
		PipelineLayoutHandle pipelineLayout = {};

		ShaderHandle vertexShader = {};
		ShaderHandle pixelShader = {};

		VertexLayoutDesc vertexLayout = {};
		PrimitiveTopology topology = PrimitiveTopology::TriangleList;

		TextureFormat colorFormat = TextureFormat::RGBA8_UNORM;
		TextureFormat depthFormat = TextureFormat::D32_FLOAT;

		RasterStateDesc rasterState = {};
		DepthStateDesc depthState = {};
		BlendStateDesc blendState = {};

		const char* debugName = nullptr;
	};

	static PipelineLayoutDesc MakeDefaultGraphicsPipelineLayoutDesc(PipelineBindingDesc* bindings, Core::u32 maxBindings) {

		Core::u32 count = 0;

		bindings[count++] = {
			PipelineBinding::UniformBuffer,
			PipelineBindingAccess::ReadOnly,
			PipelineBindingUsage::PassUniforms,
			0, // b1
			0,
			1,
			0,
			ShaderVisibility::All
		};

		bindings[count++] = {
			PipelineBinding::UniformBuffer,
			PipelineBindingAccess::ReadOnly,
			PipelineBindingUsage::ObjectUniforms,
			1, // b1
			0,
			1,
			0,
			ShaderVisibility::All
		};

		bindings[count++] = {
			PipelineBinding::UniformBuffer,
			PipelineBindingAccess::ReadOnly,
			PipelineBindingUsage::MaterialUniforms,
			2, // b2
			0,
			1,
			0,
			ShaderVisibility::Pixel
		};

		bindings[count++] = {
			PipelineBinding::Texture,
			PipelineBindingAccess::ReadOnly,
			PipelineBindingUsage::MaterialTexture,
			0, // t0...t3
			0,
			kMaterialTextureSlotCount,
			0,
			ShaderVisibility::Pixel
		};

		bindings[count++] = {
			PipelineBinding::Sampler,
			PipelineBindingAccess::ReadOnly,
			PipelineBindingUsage::MaterialSampler,
			0, // s0
			0,
			1,
			0,
			ShaderVisibility::Pixel
		};

		PipelineLayoutDesc desc = {};
		desc.bindings = bindings;
		desc.bindingCount = count;
		desc.debugName = "DefaultGraphicsPipelineLayout";
		return desc;
	}

	// ---------------------------------------------------------------------
	// Sampler
	// ---------------------------------------------------------------------

	enum class TextureFilter : Core::u8 {
		Nearest = 0,
		Linear
	};

	enum class TextureAddressMode : Core::u8 {
		Wrap = 0,
		Mirror,
		Clamp,
		Border
	};

	struct SamplerDesc {
		TextureFilter minFilter = TextureFilter::Linear;
		TextureFilter magFilter = TextureFilter::Linear;
		TextureFilter mipFilter = TextureFilter::Linear;

		TextureAddressMode addressU = TextureAddressMode::Wrap;
		TextureAddressMode addressV = TextureAddressMode::Wrap;
		TextureAddressMode addressW = TextureAddressMode::Wrap;

		Core::f32 mipLODBias = 0.0f;
		Core::u32 maxAnisotropy = 1;

		bool comparisonEnabled = false;
		CompareOp comparisonOp = CompareOp::Always;

		Core::f32 borderColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

		Core::f32 minLOD = 0.0f;
		Core::f32 maxLOD = 3.402823466e+38F;

		const char* debugName = nullptr;
	};

	inline SamplerDesc MakeLinearWrapSamplerDesc(const char* debugName = nullptr) {
		SamplerDesc d = {};
		d.minFilter = TextureFilter::Linear;
		d.magFilter = TextureFilter::Linear;
		d.mipFilter = TextureFilter::Linear;
		d.addressU = TextureAddressMode::Wrap;
		d.addressV = TextureAddressMode::Wrap;
		d.addressW = TextureAddressMode::Wrap;
		d.maxAnisotropy = 1;
		d.debugName = debugName;
		return d;
	}

	inline SamplerDesc MakeLinearClampSamplerDesc(const char* debugName = nullptr) {
		SamplerDesc d = MakeLinearWrapSamplerDesc(debugName);
		d.addressU = TextureAddressMode::Clamp;
		d.addressV = TextureAddressMode::Clamp;
		d.addressW = TextureAddressMode::Clamp;
		return d;
	}

	inline SamplerDesc MakeNearestWrapSamplerDesc(const char* debugName = nullptr) {
		SamplerDesc d = {};
		d.minFilter = TextureFilter::Nearest;
		d.magFilter = TextureFilter::Nearest;
		d.mipFilter = TextureFilter::Nearest;
		d.addressU = TextureAddressMode::Wrap;
		d.addressV = TextureAddressMode::Wrap;
		d.addressW = TextureAddressMode::Wrap;
		d.maxAnisotropy = 1;
		d.debugName = debugName;
		return d;
	}

	inline SamplerDesc MakeNearestClampSamplerDesc(const char* debugName = nullptr) {
		SamplerDesc d = MakeNearestWrapSamplerDesc(debugName);
		d.addressU = TextureAddressMode::Clamp;
		d.addressV = TextureAddressMode::Clamp;
		d.addressW = TextureAddressMode::Clamp;
		return d;
	}

	// ---------------------------------------------------------------------
	// Draw
	// ---------------------------------------------------------------------

	struct DrawItem {
		MeshHandle mesh = {};
		MaterialHandle material = {};

		UniformBinding passUniforms = {};
		UniformBinding objectUniforms = {};

		Core::u64 sortKey = 0;
	};

	inline bool operator<(const DrawItem& a, const DrawItem& b) {
		return a.sortKey < b.sortKey;
	}
}

#endif  
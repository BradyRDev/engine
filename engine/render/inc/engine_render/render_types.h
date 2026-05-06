#ifndef ENGINE_RENDER_TYPES_H_
#define ENGINE_RENDER_TYPES_H_

#include <engine_core/types.h>
#include <engine_render/render_handles.h>
#include <engine_render/render_states.h>

namespace ENGINE {

	struct RenderInitDesc {
		void* windowHandle = nullptr;
		u32 width = 0;
		u32 height = 0;
		u32 backBufferCount = 3;
		bool enableDebug = false;
		bool vsync = true;
		bool allowTearing = true;
	};

	enum class TextureFormat : u16 {
		Unknown = 0,
		RGBA8_UNORM,
		BGRA8_UNORM,
		RGBA16_FLOAT,
		D24_UNORM_S8_UINT,
		D32_FLOAT
	};

	enum class IndexFormat : u8 {
		Unknown = 0,
		UInt16,
		UInt32
	};

	// ---------------------------------------------------------------------
	// Input Layout
	// ---------------------------------------------------------------------

	enum class VertexSemantic : u8 {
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

	enum class VertexElementFormat : u8 {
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

	enum class VertexInputRate : u8 {
		PerVertex = 0,
		PerInstance
	};

	struct VertexAttributeDesc {
		VertexSemantic semantic = VertexSemantic::Unknown;
		u8 semanticIndex = 0;
		VertexElementFormat format = VertexElementFormat::Unknown;
		u16 offset = 0;
		u8 inputSlot = 0;
		VertexInputRate inputRate = VertexInputRate::PerVertex;
	};

	struct VertexLayoutDesc {
		const VertexAttributeDesc* attributes = nullptr;
		u32 attributeCount = 0;
		u32 stride = 0;
	};

	// ---------------------------------------------------------------------
	// Mesh
	// ---------------------------------------------------------------------

	enum class PrimitiveTopology : u8 {
		Unknown = 0,
		TriangleList,
		TriangleStrip,
		LineList,
		LineStrip
	};

	struct MeshDesc {
		const void* vertexData = nullptr;
		u32 vertexCount = 0;
		u32 vertexStride = 0;
		VertexLayoutDesc vertexLayout = {};

		const void* indexData = nullptr;
		u32 indexCount = 0;
		IndexFormat indexFormat = IndexFormat::Unknown;

		PrimitiveTopology topology = PrimitiveTopology::TriangleList;

		const char* debugName = nullptr;
	};

	// ---------------------------------------------------------------------
	// Shaders
	// ---------------------------------------------------------------------

	enum class ShaderStage : u8 {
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

	enum class BufferUsage : u8 {
		Unknown = 0,
		Vertex,
		Index,
		Constant,
		Upload
	};

	enum class CPUAccessMode : u8 {
		None = 0,
		Read,
		Write,
		ReadWrite
	};

	enum class BufferMemoryMode : u8 {
		Auto = 0,
		GPUOnly,
		CPUWrite,
		CPURead
	};

	struct BufferDesc {
		u64 size = 0;
		BufferUsage usage = BufferUsage::Unknown;
		CPUAccessMode cpuAccess = CPUAccessMode::None;
		BufferMemoryMode memoryMode = BufferMemoryMode::Auto;
		const void* initialData = nullptr;
		const char* debugName = nullptr;
	};

	struct ConstantBufferBinding {
		BufferHandle handle = {};
		u64 offset = 0;
	};

	inline BufferDesc MakeVertexBufferDesc(u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Vertex;
		d.cpuAccess = CPUAccessMode::None;
		d.memoryMode = BufferMemoryMode::GPUOnly;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	inline BufferDesc MakeIndexBufferDesc(u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Index;
		d.cpuAccess = CPUAccessMode::Write;
		d.memoryMode = BufferMemoryMode::GPUOnly;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	inline BufferDesc MakeConstantBufferDesc(u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
		BufferDesc d = {};
		d.size = size;
		d.usage = BufferUsage::Constant;
		d.cpuAccess = CPUAccessMode::Write;
		d.memoryMode = BufferMemoryMode::CPUWrite;
		d.initialData = initialData;
		d.debugName = debugName;
		return d;
	}

	inline BufferDesc MakeUploadBufferDesc(u64 size, const void* initialData = nullptr, const char* debugName = nullptr) {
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
	// Graphics Pipeline
	// ---------------------------------------------------------------------

	struct GraphicsPipelineDesc {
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

	// ---------------------------------------------------------------------
	// Draw
	// ---------------------------------------------------------------------

	struct DrawItem {
		MeshHandle mesh = {};
		PipelineHandle pipeline = {};

		ConstantBufferBinding passCB = {};
		ConstantBufferBinding objectCB = {};

		u64 sortKey = 0;
	};

	inline bool operator<(const DrawItem& a, const DrawItem& b) {
		return a.sortKey < b.sortKey;
	}

}

#endif  
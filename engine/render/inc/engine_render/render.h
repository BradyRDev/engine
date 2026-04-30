#ifndef ENGINE_RENDER_H_
#define ENGINE_RENDER_H_

#include <engine_render/render_types.h>
#include <engine_render/render_handles.h>

namespace ENGINE {

	bool Render_Init(const RenderInitDesc& desc);
	void Render_Shutdown();

	void Render_BeginFrame();
	void Render_EndFrame();
	void Render_Present();
	void Render_Submit(const DrawItem& item);

	void Render_Resize(u32 width, u32 height);

	u32 Render_GetWidth();
	u32 Render_GetHeight();
	bool Render_IsVsyncEnabled();
	bool Render_IsTearingEnabled();

	BufferHandle Render_CreateBuffer(const BufferDesc& desc);
	bool Render_UpdateBuffer(BufferHandle buffer, const void* data, u64 size, u64 offset = 0);
	void Render_DestroyBuffer(BufferHandle buffer);
	ConstantBufferBinding Render_AllocateConstantBuffer(const void* data, u64 size);

	ShaderHandle Render_CreateShader(const ShaderDesc& desc);
	void Render_DestroyShader(ShaderHandle shader);

	PipelineHandle Render_CreateGraphicsPipeline(const GraphicsPipelineDesc& desc);
	void Render_DestroyPipeline(PipelineHandle pipeline);

	MeshHandle Render_CreateMesh(const MeshDesc& desc);
	void Render_DestroyMesh(MeshHandle handle);

}

#endif
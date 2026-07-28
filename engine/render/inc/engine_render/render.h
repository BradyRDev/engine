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

	void Render_Resize(Core::u32 width, Core::u32 height);

	Core::u32 Render_GetWidth();
	Core::u32 Render_GetHeight();
	bool Render_IsVsyncEnabled();
	bool Render_IsTearingEnabled();

	BufferHandle Render_CreateBuffer(const BufferDesc& desc);
	bool Render_UpdateBuffer(BufferHandle buffer, const void* data, Core::u64 size, Core::u64 offset = 0);
	void Render_DestroyBuffer(BufferHandle buffer);
	UniformBinding Render_UploadUniformBufferData(BufferHandle handle, const void* data, Core::u64 size);
	void Render_ResetUniformBuffer(BufferHandle handle);

	ShaderHandle Render_CreateShader(const ShaderDesc& desc);
	void Render_DestroyShader(ShaderHandle shader);

	PipelineLayoutHandle Render_CreatePipelineLayout(const PipelineLayoutDesc& desc);
	void Render_DestroyPipelineLayout(PipelineLayoutHandle handle);

	PipelineHandle Render_CreateGraphicsPipeline(const PipelineDesc& desc);
	void Render_DestroyPipeline(PipelineHandle pipeline);

	MaterialHandle Render_CreateMaterial(const MaterialDesc& desc);
	void Render_DestroyMaterial(MaterialHandle handle);

	MeshHandle Render_CreateMesh(const MeshDesc& desc);
	void Render_DestroyMesh(MeshHandle handle);

	SamplerHandle Render_CreateSampler(const SamplerDesc& desc);
	void Render_DestroySampler(SamplerHandle handle);

	TextureHandle Render_CreateTexture2D(const TextureDesc& desc);
	void Render_DestroyTexture(TextureHandle handle);

	// Default Textures
	TextureHandle Render_GetDefaultWhiteTexture();
	TextureHandle Render_GetDefaultBlackTexture();
	TextureHandle Render_GetDefaultFlatNormalTexture();
	TextureHandle Render_GetDefaultMetallicRoughnessTexture();

}

#endif
#pragma once

#include <danikk_space_engine/render/dynamic_mesh.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	struct HumanState;

	/** @brief Batches posed Minecraft-style skin geometry for one frame. */
	class MinecraftHumanRenderSystem
	{
	public:
		void init();
		void shutdown();
		void beginBatch();
		void appendHuman(const HumanState& human, const mat4& body_matrix, HumanSkinId skin_id);
		void render();

	private:
		struct SkinAtlasRegion
		{
			vec2 uv_offset;
			vec2 uv_scale;
		};

		Texture skin_atlas;
		DynamicArray<SkinAtlasRegion> skin_regions;
		DynamicMesh<DefaultVertex> body_geometry;
		DynamicMesh<DefaultVertex> overlay_geometry;
		Mesh body_mesh;
		Mesh overlay_mesh;
	};
}

#include <glad/glad.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_space_engine/assets/minecraft_skin.h>
#include <danikk_space_engine/systems/human_render/minecraft.h>
#include <danikk_space_engine/diagnostics/profiler.h>

#include "internal.h"

namespace danikk_space_engine
{
	namespace
	{
		// The bundled atlas is produced by scripts/build_human_skin_atlas.py.
		constexpr uint32 skin_slot_count = human_skin_ids::tsumi_bukuro + 1;
		constexpr float skin_pixels = 64.0f;
		constexpr float tile_pixels = skin_pixels + 2.0f;
		constexpr float atlas_width = tile_pixels * skin_slot_count;

		void appendMinecraftPart(DynamicMesh<DefaultVertex>& geometry, const DefaultVertex* source, const mat4& matrix, const vec2& uv_offset, const vec2& uv_scale)
		{
			for(uint8 face = 0; face < 6; ++face)
			{
				const DefaultVertex* source_face = source + face * 4;
				const vec3 normal = glm::normalize(vec3(matrix * vec4(source_face[0].normal, 0.0f)));
				DefaultVertex quad[4];
				for(uint8 corner = 0; corner < 4; ++corner)
				{
					const DefaultVertex& vertex = source_face[corner];
					quad[corner] = DefaultVertex(vec3(matrix * vec4(vertex.pos, 1.0f)), normal, uv_offset + vertex.uv * uv_scale);
				}
				geometry.addQuad(quad);
			}
		}
	}

	void MinecraftHumanRenderSystem::init()
	{
		if(skin_atlas.isNull())
		{
		skin_atlas.load("minecraft_skins/human_skin_atlas");
		}
		skin_regions.resize(skin_slot_count);
		for(uint32 slot = 0; slot < skin_slot_count; ++slot)
		{
			skin_regions[slot].uv_offset = vec2((tile_pixels * slot + 1.0f) / atlas_width, 1.0f / tile_pixels);
			skin_regions[slot].uv_scale = vec2(skin_pixels / atlas_width, skin_pixels / tile_pixels);
		}
	}

	void MinecraftHumanRenderSystem::shutdown()
	{
		body_mesh.free();
		overlay_mesh.free();
		skin_atlas.free();
		skin_regions = DynamicArray<SkinAtlasRegion>();
		body_geometry = DynamicMesh<DefaultVertex>();
		overlay_geometry = DynamicMesh<DefaultVertex>();
	}

	void MinecraftHumanRenderSystem::beginBatch()
	{
		body_geometry.clear();
		overlay_geometry.clear();
	}

	void MinecraftHumanRenderSystem::appendHuman(const HumanState& human, const mat4& body_matrix, HumanSkinId skin_id)
	{
		if(skin_id >= skin_regions.size())
		{
			skin_id = human_skin_ids::none;
		}
		const MinecraftSkin& skin = getMinecraftSkinCollection().getSkin(skin_id);
		const bool has_skin = skin_id != human_skin_ids::none;
		const bool slim = skin.model_type == MinecraftSkinModelType::slim;
		const mat4 feet_matrix = glm::scale(glm::translate(body_matrix, vec3(0, 0, -0.5f)), vec3(human.getHeight()));
		mat4 body[6];
		mat4 overlay[6];
		human_render_internal::getMinecraftPartMatrices(human, slim, feet_matrix, body, overlay);
		const SkinAtlasRegion& region = skin_regions[skin_id];
		for(uint8 index = 0; index < static_cast<uint8>(HumanPart::count); ++index)
		{
			const HumanPart part = static_cast<HumanPart>(index);
			const bool slim_arm = slim && (part == HumanPart::right_arm || part == HumanPart::left_arm);
			const vec2 uv_offset = has_skin ? region.uv_offset : vec2((index + 1.5f) / atlas_width, 1.5f / tile_pixels);
			const vec2 uv_scale = has_skin ? region.uv_scale : vec2(0.0f);
			appendMinecraftPart(body_geometry, human_render_internal::getPartVertices(part, slim_arm, false), body[index], uv_offset, uv_scale);
			if(has_skin)
			{
				appendMinecraftPart(overlay_geometry, human_render_internal::getPartVertices(part, slim_arm, true), overlay[index], uv_offset, uv_scale);
			}
		}
	}

	void MinecraftHumanRenderSystem::render()
	{
		PROFILER_WATCH();
		if(body_geometry.empty())
		{
			return;
		}
		skin_atlas.bind();
		const mat4 world_matrix(1.0f);
		glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, GL_FALSE, (float*)&world_matrix);
		const vec4 draw_color(1.0f);
		glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&draw_color);
		glDepthMask(GL_TRUE);
		glUniform1i(shader_layouts::standard_uniform::alpha_discard_enabled, 0);
		glEnable(GL_CULL_FACE);
		body_geometry.setDataToMesh(body_mesh);
		DefaultVertex::setAttributes();
		body_mesh.draw();
		if(!overlay_geometry.empty())
		{
			glUniform1i(shader_layouts::standard_uniform::alpha_discard_enabled, 1);
			glDisable(GL_CULL_FACE);
			overlay_geometry.setDataToMesh(overlay_mesh);
			DefaultVertex::setAttributes();
			overlay_mesh.draw();
			glEnable(GL_CULL_FACE);
			glUniform1i(shader_layouts::standard_uniform::alpha_discard_enabled, 0);
		}
	}
}

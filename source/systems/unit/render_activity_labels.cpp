#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/systems/faction/faction.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>

#include <danikk_space_engine/render/mesh.h>
#include <glad/glad.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_space_engine/gui/engine/font.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/human/system.h>

namespace danikk_space_engine
{
	namespace
	{
		/** @brief Returns the text shown for one hierarchical unit state. */
		LocalizationTextId getStateTextId(UnitGlobalState global_state, UnitSubstate substate)
		{
			switch(global_state)
			{
				case UnitGlobalState::war:
					switch(substate)
					{
						case UnitSubstate::pursuit: return LocalizationTextId::unit_state_pursuit;
						case UnitSubstate::attack: return LocalizationTextId::unit_state_attack;
						case UnitSubstate::reconnaissance: return LocalizationTextId::unit_state_reconnaissance;
						default: return LocalizationTextId::unit_state_war;
					}
				case UnitGlobalState::work:
					switch(substate)
					{
						case UnitSubstate::moving_to_work: return LocalizationTextId::unit_state_to_work;
						case UnitSubstate::collecting_corpses: return LocalizationTextId::unit_state_corpses;
						default: return LocalizationTextId::unit_state_work;
					}
				case UnitGlobalState::rest:
					return substate == UnitSubstate::sleep
						? LocalizationTextId::unit_state_sleep : LocalizationTextId::unit_state_idle;
			}
			return LocalizationTextId::unit_state_idle;
		}

		/** @brief Counts UTF-8 code points in a localized activity label. */
		size_t getTextCharacterCount(const char* text)
		{
			size_t character_count = 0;
			for(const unsigned char* current = reinterpret_cast<const unsigned char*>(text); *current != '\0'; ++current)
			{
				if((*current & 0xC0) != 0x80)
				{
					++character_count;
				}
			}
			return character_count;
		}

		/** @brief Adds one camera-facing quad to the shared background mesh. */
		void appendBillboardQuad(DynamicArray<DefaultVertex>& vertices,
			DynamicArray<gl_point_index_t>& indices, const vec3& center, const vec3& right,
			const vec3& up, const vec3& normal, float width, float height)
		{
			const vec3 half_right = right * (width * 0.5f);
			const vec3 half_up = up * (height * 0.5f);
			const gl_point_index_t first = static_cast<gl_point_index_t>(vertices.size());
			vertices.pushCtor(center - half_right - half_up, normal, vec2(0.0f));
			vertices.pushCtor(center + half_right - half_up, normal, vec2(0.0f));
			vertices.pushCtor(center + half_right + half_up, normal, vec2(0.0f));
			vertices.pushCtor(center - half_right + half_up, normal, vec2(0.0f));
			const gl_point_index_t quad[] = {
				first, first + 1, first + 2, first, first + 2, first + 3};
			for(gl_point_index_t index : quad) indices.push(index);
		}
	}

	/** @copydoc UnitSystem::drawActivityLabels */
	void UnitSystem::drawActivityLabels() const
	{
		PROFILER_WATCH();
		static FontMesh text_mesh;
		static Mesh panel_mesh;
		static DynamicArray<DefaultVertex> panel_vertices;
		static DynamicArray<gl_point_index_t> panel_indices;
		text_mesh.clear();
		panel_vertices.clear();
		panel_indices.clear();

		const glm::dvec3 camera_position = world.getCameraSystem().getWorldPosition();
		const CameraSystem& camera = world.getCameraSystem();
		const vec3 camera_front = glm::normalize(camera.getFront());
		const vec3 camera_up = glm::normalize(camera.getUp());
		const vec3 camera_right = glm::normalize(glm::cross(camera_front, camera_up));
		const vec3 billboard_normal = glm::normalize(glm::cross(camera_right, camera_up));
		const mat4 view = glm::lookAt(vec3(0.0f), camera_front, camera_up);
		const mat4 projection = camera.getProjectionMatrix();
		constexpr vec2 glyph_size(0.075f, 0.12f);
		constexpr float glyph_spacing = 0.012f;
		constexpr float panel_padding_x = 0.05f;
		constexpr float panel_height = 0.18f;

		for(const HumanData& data : world.getHumanSystem().getHumans())
		{
			if(!world.getWorldBodySystem().isWorldBodyActive(data.world_body_id)) continue;
			const HumanState& human = data;
			if(human.hasDeathTimestamp() || human.faction_id >= world.getFactionSystem().size()
				|| world.getFactionSystem().getRelation(base_faction_ids::player, human.faction_id).type
					!= FactionRelationType::allied) continue;

			UnitGlobalState global_state;
			UnitSubstate substate;
			if(!getState(data.id, data.generation_id, global_state, substate)) continue;
			const char* label = getLocalizationSystem().getText(getStateTextId(global_state, substate));
			const size_t character_count = getTextCharacterCount(label);
			const float text_width = character_count * glyph_size.x
				+ (character_count - 1) * glyph_spacing;
			const float panel_width = text_width + panel_padding_x * 2.0f;

			const glm::dvec3 human_position = world.getHumanSystem().getWorldPosition(data);
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(data.world_body_id);
			vec3 human_up = vec3(body.rotation * glm::dvec3(human.up));
			if(glm::length(human_up) <= 1e-6f) human_up = vec3(0.0f, 0.0f, 1.0f);
			human_up = glm::normalize(human_up);
			const glm::dvec3 label_world_position = human_position
				+ glm::dvec3(human_up) * (human.getHeight() * 0.5 + 0.16)
				+ glm::dvec3(camera_right) * 0.20
				+ glm::dvec3(billboard_normal) * 0.6;
			const vec3 camera_relative_position = vec3(label_world_position - camera_position);
			const vec4 clip_position = projection * view * vec4(camera_relative_position, 1.0f);
			if(clip_position.w <= 0.0f) continue;
			const vec3 ndc = vec3(clip_position) / clip_position.w;
			if(ndc.x < -1.0f || ndc.x > 1.0f || ndc.y < -1.0f || ndc.y > 1.0f
				|| ndc.z < -1.0f || ndc.z > 1.0f) continue;

			const vec3 label_center = camera_relative_position;
			appendBillboardQuad(panel_vertices, panel_indices, label_center, camera_right,
				camera_up, billboard_normal, panel_width, panel_height);
			getStaticAssetCollection().base_font.append3DText(text_mesh, String(label),
				label_center + billboard_normal * 0.003f, camera_right, camera_up,
				glyph_size, glyph_spacing);
		}
		if(panel_indices.size() == 0) return;

		getStaticAssetCollection().bullet_tracer_shader.use();
		camera.applyViewMatrix();
		camera.applyProjection();
		const mat4 world_matrix(1.0f);
		glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, GL_FALSE, (float*)&world_matrix);
		glDepthMask(GL_FALSE);
		if(panel_indices.size() > 0)
		{
			panel_mesh.setData(reinterpret_cast<const float*>(panel_vertices.data()),
				panel_vertices.size() * sizeof(DefaultVertex) / sizeof(float),
				panel_indices.data(), panel_indices.size());
			DefaultVertex::setAttributes();
			getStaticAssetCollection().white_texture.bind();
			const vec4 panel_color(0.055f, 0.065f, 0.075f, 1.0f);
			glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&panel_color);
			panel_mesh.draw();
		}
		for(FontMeshBatch& batch : text_mesh.getBatches())
		{
			if(batch.geometry.empty()) continue;
			batch.geometry.setDataToMesh(batch.mesh);
			DefaultVertex::setAttributes();
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, batch.atlas_texture_handle);
			const vec4 text_color(0.92f, 0.94f, 0.97f, 1.0f);
			glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&text_color);
			batch.mesh.draw();
		}
		glDepthMask(GL_TRUE);
		getStaticAssetCollection().base3d_shader.use(true);
	}
}

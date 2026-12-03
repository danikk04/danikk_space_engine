#include <cmath>

#include <glad/glad.h>
#include <danikk_framework/log.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_space_engine/assets/minecraft_skin.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/diagnostics/profiler.h>

#include "internal.h"

namespace danikk_space_engine
{
	namespace human_render_internal
	{
		HumanSkinId getMinecraftAppearanceSkinId(const HumanState& human)
		{
			switch(human.appearance.render_type)
			{
				case HumanRenderType::minecraft_style:
					return human.appearance.skin_id;
				case HumanRenderType::model_3d:
				{
					static bool reported_unimplemented = false;
					if(!reported_unimplemented)
					{
						formatLogWarning("3D human rendering is not implemented; using default Minecraft appearance");
						reported_unimplemented = true;
					}
					return human_skin_ids::none;
				}
			}
			formatFatalError("Unknown human render type %", static_cast<uint32>(human.appearance.render_type));
			return human_skin_ids::none;
		}

		void getMinecraftPartMatrices(const HumanState& human, bool slim, const mat4& feet_matrix, mat4 (&body)[6], mat4 (&overlay)[6])
		{
			constexpr float minecraft_skin_pixel_size = 1.0f / 32.0f;
			const HumanDefinition& definition = getStaticAssetCollection().human_definition;
			const float swing = std::sin(human.walk_phase) * human.walk_amplitude;
			const float weapon_pitch = 1.570796327f + glm::clamp(human.getWeaponAimPitch(), -0.8f, 0.8f);
			for(size_t index = 0; index < static_cast<size_t>(HumanPart::count); ++index)
			{
				const HumanPartDefinition& part = definition.parts[index];
				const bool right_arm = index == static_cast<size_t>(HumanPart::right_arm);
				const bool left_arm = index == static_cast<size_t>(HumanPart::left_arm);
				vec3 pivot = part.pivot;
				vec3 size = part.size;
				if(slim && (right_arm || left_arm))
				{
					pivot.x = (right_arm ? 1.0f : -1.0f) * (0.125f + 1.5f / 32.0f);
					size.x = 3.0f / 32.0f;
				}

				mat4 joint(1.0f);
				if(index == static_cast<size_t>(HumanPart::head))
				{
					joint = glm::rotate(joint, human.getHeadPitch(), vec3(1, 0, 0));
				}
				else if(index >= static_cast<size_t>(HumanPart::right_arm))
				{
					float angle = (right_arm || index == static_cast<size_t>(HumanPart::left_leg)) ? swing : -swing;
					if(human.arm_pose == HumanArmPose::corpse_spread && (right_arm || left_arm))
					{
						joint = glm::rotate(joint, right_arm ? -human.corpse_arm_spread_angles.x : human.corpse_arm_spread_angles.y, vec3(0, 1, 0));
						angle = 0.0f;
					}
					else if(human.arm_pose == HumanArmPose::weapon_ready && (right_arm || left_arm))
					{
						if(left_arm)
						{
							joint = glm::rotate(joint, -0.610865238f, vec3(0, 0, 1));
						}
						angle = weapon_pitch;
					}
					joint = glm::rotate(joint, angle, vec3(1, 0, 0));
				}
				const mat4 part_matrix = feet_matrix * glm::translate(mat4(1.0f), pivot) * joint * glm::translate(mat4(1.0f), part.center_offset);
				body[index] = glm::scale(part_matrix, size);
				overlay[index] = glm::scale(part_matrix, size + vec3(2.0f * minecraft_skin_pixel_size));
			}
		}
	}

	void drawHumanAppearance(const HumanState& human, const mat4& world_matrix, const vec4& color_tint)
	{
		PROFILER_WATCH();
		MinecraftSkin& skin = getMinecraftSkinCollection().getSkin(human_render_internal::getMinecraftAppearanceSkinId(human));
		const bool slim = skin.model_type == MinecraftSkinModelType::slim;
		const bool has_skin = skin.texture != nullptr;
		if(has_skin)
		{
			skin.texture->bind();
		}
		else
		{
			getStaticAssetCollection().white_texture.bind();
		}
		mat4 body[6];
		mat4 overlay[6];
		human_render_internal::getMinecraftPartMatrices(human, slim, world_matrix, body, overlay);
		HumanDefinition& definition = getStaticAssetCollection().human_definition;
		for(size_t index = 0; index < static_cast<size_t>(HumanPart::count); ++index)
		{
			HumanPartDefinition& part = definition.parts[index];
			const bool slim_arm = slim && (index == static_cast<size_t>(HumanPart::right_arm) || index == static_cast<size_t>(HumanPart::left_arm));
			const vec4 draw_color((has_skin ? vec3(1.0f) : part.color) * vec3(color_tint), color_tint.a);
			glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&draw_color);
			glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, GL_FALSE, (float*)&body[index]);
			(slim_arm ? part.slim_mesh : part.mesh).draw();
		}
		if(!has_skin)
		{
			return;
		}
		glDepthMask(GL_TRUE);
		glUniform1i(shader_layouts::standard_uniform::alpha_discard_enabled, 1);
		glDisable(GL_CULL_FACE);
		glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&color_tint);
		for(size_t index = 0; index < static_cast<size_t>(HumanPart::count); ++index)
		{
			HumanPartDefinition& part = definition.parts[index];
			const bool slim_arm = slim && (index == static_cast<size_t>(HumanPart::right_arm) || index == static_cast<size_t>(HumanPart::left_arm));
			glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, GL_FALSE, (float*)&overlay[index]);
			(slim_arm ? part.slim_overlay_mesh : part.overlay_mesh).draw();
		}
		glEnable(GL_CULL_FACE);
		glUniform1i(shader_layouts::standard_uniform::alpha_discard_enabled, 0);
	}
}

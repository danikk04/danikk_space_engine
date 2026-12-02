#include <danikk_space_engine/core/runtime.h>
#include <cmath>

#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/human_render/system.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

#include "internal.h"

namespace danikk_space_engine
{
	HumanRenderSystem::HumanRenderSystem(World& world) : world(world)
	{
	}

	void HumanRenderSystem::init()
	{
		minecraft_renderer.init();
	}

	void HumanRenderSystem::shutdown()
	{
		minecraft_renderer.shutdown();
	}

	bool HumanRenderSystem::isHumanVisible(const glm::dvec3& relative_position, double radius, const glm::dvec4 (&planes)[6]) const
	{
		for(const glm::dvec4& plane : planes)
		{
			if(glm::dot(glm::dvec3(plane), relative_position) + plane.w < -radius)
			{
				return false;
			}
		}
		return true;
	}

	mat4 HumanRenderSystem::getHumanRenderMatrix(const HumanData& human, const glm::dvec3& relative_position) const
	{
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(human.world_body_id);
		vec3 local_up = human.body_pose == HumanBodyPose::standing ? human.up : human.ground_normal;
		if(glm::length(local_up) <= 1e-6f)
		{
			local_up = human.up;
		}
		local_up = glm::normalize(local_up);
		const vec3 forward = human.getForward();
		vec3 local_forward = forward - local_up * glm::dot(forward, local_up);
		if(glm::length(local_forward) <= 1e-6f)
		{
			local_forward = vec3(0, 1, 0) - local_up * local_up.y;
			if(glm::length(local_forward) <= 1e-6f)
			{
				local_forward = vec3(1, 0, 0) - local_up * local_up.x;
			}
		}
		local_forward = glm::normalize(local_forward);
		const vec3 local_right = glm::normalize(glm::cross(local_forward, local_up));
		local_forward = glm::normalize(glm::cross(local_up, local_right));
		mat4 matrix(1.0f);
		matrix[0] = vec4(vec3(body.rotation * glm::dvec3(local_right)), 0.0f);
		matrix[1] = vec4(vec3(body.rotation * glm::dvec3(local_forward)), 0.0f);
		matrix[2] = vec4(vec3(body.rotation * glm::dvec3(local_up)), 0.0f);
		matrix[3] = vec4(vec3(relative_position), 1.0f);
		if(human.body_pose != HumanBodyPose::standing)
		{
			const float angle = glm::radians(human.body_pose == HumanBodyPose::lying_on_back ? 90.0f : -90.0f);
			matrix = glm::rotate(matrix, angle, vec3(1, 0, 0));
		}
		return matrix;
	}

	void HumanRenderSystem::render()
	{
		PROFILER_WATCH();
		const HumanSystem& humans = world.getHumanSystem();
		const CameraSystem& camera = world.getCameraSystem();
		const glm::dvec3 camera_position = camera.getWorldPosition();
		const glm::dvec3 front(camera.getFront());
		const glm::dvec3 up(camera.getUp());
		const glm::dvec3 right = glm::normalize(glm::cross(front, up));
		const double vertical = std::tan(glm::radians(static_cast<double>(camera.vertical_fov_degrees) * 0.5));
		const double horizontal = vertical * static_cast<double>(screen_ratio_gz);
		const glm::dvec4 planes[6] = {
			{front, -camera.near_clip_distance},
			{-front, camera.far_clip_distance},
			{glm::normalize(front * horizontal + right), 0.0},
			{glm::normalize(front * horizontal - right), 0.0},
			{glm::normalize(front * vertical + up), 0.0},
			{glm::normalize(front * vertical - up), 0.0},
		};
		minecraft_renderer.beginBatch();
		for(const HumanData& human : humans.getHumans())
		{
			if(!world.getWorldBodySystem().isWorldBodyActive(human.world_body_id))
			{
				continue;
			}
			const glm::dvec3 relative_position = humans.getWorldPosition(human) - camera_position;
			const double radius = glm::max(2.0, 1.5 * static_cast<double>(human.getHeight()));
			if(!isHumanVisible(relative_position, radius, planes))
			{
				continue;
			}
			const mat4 body_matrix = getHumanRenderMatrix(human, relative_position);
			const HumanSkinId skin_id = human_render_internal::getMinecraftAppearanceSkinId(human);
			minecraft_renderer.appendHuman(human, body_matrix, skin_id);
			human_render_internal::drawEquippedWeapons(human.inventory, human, body_matrix);
		}
		minecraft_renderer.render();
	}
}

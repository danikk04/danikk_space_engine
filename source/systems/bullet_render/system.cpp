#include <glad/glad.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/bullet_render/system.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	namespace
	{
		void appendTracer(DynamicMesh<DefaultVertex>& geometry, const BulletData& bullet, const WorldBody& body, const glm::dvec3& camera_position)
		{
			const glm::dvec3 velocity(bullet.velocity);
			const double speed = glm::length(velocity);
			if(speed <= 0.000001 || bullet.age <= 0.0f)
			{
				return;
			}
			const glm::dvec3 forward = body.rotation * (velocity / speed);
			const double step_length = glm::length(bullet.body_local_position - bullet.previous_position);
			const double trail_length = glm::min(speed * static_cast<double>(bullet.age), glm::max(step_length, glm::min(speed * 0.12, 12.0)));
			const glm::dvec3 anchor = body.position - camera_position;
			const glm::dvec3 end = anchor + body.rotation * bullet.body_local_position;
			const glm::dvec3 start = anchor + body.rotation * bullet.previous_position - forward * glm::max(0.0, trail_length - step_length);
			const glm::dvec3 to_camera = -(start + end) * 0.5;
			glm::dvec3 side = glm::cross(forward, to_camera);
			if(glm::dot(side, side) <= 1e-10)
			{
				const glm::dvec3 fallback_axis = glm::abs(forward.z) < 0.9 ? glm::dvec3(0, 0, 1) : glm::dvec3(0, 1, 0);
				side = glm::cross(forward, fallback_axis);
			}
			side = glm::normalize(side) * 0.025;
			glm::dvec3 normal = glm::normalize(glm::cross(forward, side));
			if(glm::dot(normal, to_camera) < 0.0)
			{
				side = -side;
				normal = -normal;
			}
			const DefaultVertex quad[4] = {
				{vec3(start - side), vec3(normal), vec2(0, 0)},
				{vec3(end - side), vec3(normal), vec2(1, 0)},
				{vec3(end + side), vec3(normal), vec2(1, 1)},
				{vec3(start + side), vec3(normal), vec2(0, 1)},
			};
			geometry.addQuad(quad);
		}
	}

	BulletRenderSystem::BulletRenderSystem(World& world) : world(world)
	{
	}

	void BulletRenderSystem::render()
	{
		PROFILER_WATCH();
		tracer_geometry.clear();
		const auto& bullets = world.getBulletSystem().getBullets();
		if(bullets.empty())
		{
			return;
		}
		const CameraSystem& camera = world.getCameraSystem();
		const glm::dvec3 camera_position = camera.getWorldPosition();
		const WorldBodySystem& bodies = world.getWorldBodySystem();
		for(const BulletData& bullet : bullets)
		{
			if(bodies.isWorldBodyActive(bullet.world_body_id))
			{
				appendTracer(tracer_geometry, bullet, bodies.getWorldBody(bullet.world_body_id), camera_position);
			}
		}
		if(tracer_geometry.empty())
		{
			return;
		}

		getStaticAssetCollection().bullet_tracer_shader.use();
		camera.applyViewMatrix();
		camera.applyProjection();
		getStaticAssetCollection().white_texture.bind();
		const vec4 draw_color(1, 1, 0, 1);
		glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&draw_color);
		const mat4 world_matrix(1.0f);
		glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, GL_FALSE, (float*)&world_matrix);
		tracer_geometry.setDataToMesh(tracer_mesh);
		DefaultVertex::setAttributes();
		tracer_mesh.draw();
		getStaticAssetCollection().base3d_shader.use(true);
	}

	void BulletRenderSystem::shutdown()
	{
		tracer_mesh.free();
		tracer_geometry = DynamicMesh<DefaultVertex>();
	}
}

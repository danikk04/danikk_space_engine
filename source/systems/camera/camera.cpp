#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/camera/camera.h>

#include <danikk_space_engine/core/window.h>
#include <glad/glad.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_framework/log.h>

#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	void CameraSystem::init()
	{
		danikk_framework::formatLogInfo("Init CameraSystem");
		unbind();
	}
	void CameraSystem::shutdown()
	{
		danikk_framework::formatLogInfo("Shutdown CameraSystem");
		unbind();
	}
	namespace
	{
		/** @brief Applies yaw to the camera's tangent-plane forward reference. */
		vec3 getHorizontalHeading(const CameraSystem& camera)
		{
			const vec3 up = glm::normalize(camera.surface_up);
			const vec3 forward = glm::normalize(
				camera.yaw_reference_forward - up * glm::dot(camera.yaw_reference_forward, up));
			const vec3 right = glm::normalize(glm::cross(forward, up));
			return glm::normalize(forward * cos(camera.rotation.x) + right * sin(camera.rotation.x));
		}
	}

	/** @copydoc CameraSystem::bind */
	void CameraSystem::bind(WorldBodyId new_body_id, const glm::dvec3& new_body_local_position)
	{
		if(new_body_id == static_cast<WorldBodyId>(-1)
			|| !getWorldBodySystem().isWorldBodyActive(new_body_id))
		{
			danikk_space_engine::formatFatalError("Camera must bind to an active WorldBody");
		}
		body_id = new_body_id;
		body_local_position = new_body_local_position;
		surface_up = vec3(0.0f, 0.0f, 1.0f);
		yaw_reference_forward = vec3(1.0f, 0.0f, 0.0f);
		rotation = vec3(0.0f);
		vertical_fov_degrees = 90.0f;
		near_clip_distance = 0.1f;
		far_clip_distance = 10000.0f;
		setProjectionMode(CameraProjectionMode::near_clip,
			near_clip_distance, far_clip_distance);
	}

	/** @copydoc CameraSystem::unbind */
	void CameraSystem::unbind()
	{
		body_id = static_cast<WorldBodyId>(-1);
		body_local_position = glm::dvec3(0.0);
		setProjectionMode(CameraProjectionMode::near_clip,
			near_clip_distance, far_clip_distance);
	}

	/** @copydoc CameraSystem::setProjectionMode */
	void CameraSystem::setProjectionMode(CameraProjectionMode mode,
		float new_near_clip_distance, float new_far_clip_distance)
	{
		projection_mode = mode;
		projection_near_clip_distance = new_near_clip_distance;
		projection_far_clip_distance = new_far_clip_distance;
	}

	/** @copydoc CameraSystem::validateBinding */
	void CameraSystem::validateBinding() const
	{
		if(body_id == static_cast<WorldBodyId>(-1)
			|| !getWorldBodySystem().isWorldBodyActive(body_id))
		{
			danikk_space_engine::formatFatalError("Camera is not bound to an active WorldBody");
		}
	}

	/** @copydoc CameraSystem::getWorldBodyId */
	WorldBodyId CameraSystem::getWorldBodyId() const
	{
		validateBinding();
		return body_id;
	}

	/** @copydoc CameraSystem::getBodyLocalPosition */
	const glm::dvec3& CameraSystem::getBodyLocalPosition() const
	{
		validateBinding();
		return body_local_position;
	}

	/** @copydoc CameraSystem::getFront */
	vec3 CameraSystem::getFront() const
	{
		validateBinding();
		const vec3 up = glm::normalize(surface_up);
		const vec3 heading = getHorizontalHeading(*this);
		return glm::normalize(heading * cos(rotation.y) + up * sin(rotation.y));
	}

	/** @copydoc CameraSystem::getUp */
	vec3 CameraSystem::getUp() const
	{
		const vec3 front = getFront();
		const vec3 heading = getHorizontalHeading(*this);
		const vec3 right = glm::normalize(glm::cross(heading, surface_up));
		const vec3 base_up = glm::normalize(glm::cross(right, front));
		const mat4 roll_matrix = glm::rotate(mat4(1.0f), rotation.z, front);
		return glm::normalize(vec3(roll_matrix * vec4(base_up, 0.0f)));
	}

	/** @copydoc CameraSystem::getRight */
	vec3 CameraSystem::getRight() const
	{
		return glm::normalize(glm::cross(getFront(), getUp()));
	}

	/** @copydoc CameraSystem::getWorldPosition */
	glm::dvec3 CameraSystem::getWorldPosition() const
	{
		validateBinding();
		const WorldBody& body = getWorldBodySystem().getWorldBody(body_id);
		return body.position + body.rotation * body_local_position;
	}

	mat4 CameraSystem::getProjectionMatrix() const
	{
		return glm::perspective(glm::radians(vertical_fov_degrees), getWindow().getRatio(),
			projection_near_clip_distance, projection_far_clip_distance);
	}

	/** @copydoc CameraSystem::moveBodyLocal */
	void CameraSystem::moveBodyLocal(const glm::dvec3& displacement)
	{
		validateBinding();
		body_local_position += displacement;
	}

	/** @copydoc CameraSystem::applyViewMatrix */
	void CameraSystem::applyViewMatrix() const
	{
		PROFILER_WATCH();
		validateBinding();
		const mat4 view_matrix = glm::lookAt(vec3(0.0f), getFront(), getUp());
		glUniformMatrix4fv(shader_layouts::standard_uniform::view, 1, GL_FALSE, (float*)&view_matrix);
	}

	/** @copydoc CameraSystem::applyProjection */
	void CameraSystem::applyProjection() const
	{
		PROFILER_WATCH();
		validateBinding();
		if(vertical_fov_degrees <= 0.0f || vertical_fov_degrees >= 180.0f
			|| projection_near_clip_distance <= 0.0f
			|| projection_far_clip_distance <= projection_near_clip_distance
			|| (projection_mode != CameraProjectionMode::near_clip
				&& projection_mode != CameraProjectionMode::far_clip))
			danikk_space_engine::formatFatalError("Camera has invalid projection parameters");
		const mat4 projection_matrix = getProjectionMatrix();
		glUniformMatrix4fv(shader_layouts::standard_uniform::projection, 1, GL_FALSE, (float*)&projection_matrix);
	}

	CameraSystem& getCameraSystem() { static CameraSystem system; return system; }
}

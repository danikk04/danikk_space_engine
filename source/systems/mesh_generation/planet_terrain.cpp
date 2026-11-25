#include <algorithm>
#include <cmath>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/mesh_generation/internal.h>
#include <danikk_engine/danikk_engine.h>

namespace danikk_space_engine
{
	namespace mesh_generation_internal
	{
		/**
		 * @brief Dispatches scalar-field meshing using the generator selected by the job.
		 * @param job Node-mesh settings and output arrays populated by the generator.
		 */
		void generatePlanetNodeGeometry(World& world, MeshGenerationJob& job)
		{
			switch(job.planet_mesh_generator)
			{
				case PlanetMeshGenerator::marching_tetrahedra:
					mesh_generation_internal::generatePlanetTerrainNodeMarchingTetrahedra(world, job);
					return;
			}
			danikk_engine::formatFatalError("Unsupported planet mesh generator %",
				static_cast<uint32>(job.planet_mesh_generator));
		}

		/**
		 * @brief Finds a solid material sample for one generated terrain triangle.
		 * @param world World providing the edited cave density and material fields.
		 * @param job Planet and node coordinates used to evaluate the fields.
		 * @param first_vertex First triangle vertex in node-local coordinates.
		 * @param second_vertex Second triangle vertex in node-local coordinates.
		 * @param third_vertex Third triangle vertex in node-local coordinates.
		 * The first sample lies half a metre behind the face. If smoothing or an irregular
		 * field gradient leaves it in air, progressively deeper samples follow the scalar
		 * field gradient. VOID is returned only if none of those points is solid.
		 */
		MaterialId getPlanetTerrainTriangleMaterial(World& world, const MeshGenerationJob& job,
			const vec3& first_vertex, const vec3& second_vertex, const vec3& third_vertex)
		{
			const vec3 face_cross = glm::cross(second_vertex - first_vertex, third_vertex - first_vertex);
			const float face_normal_length = glm::length(face_cross);
			const glm::dvec3 triangle_center = job.node_minimum
				+ (glm::dvec3(first_vertex) + glm::dvec3(second_vertex) + glm::dvec3(third_vertex)) / 3.0;
			glm::dvec3 inward_direction(0.0);
			if(face_normal_length > 1e-9f)
			{
				inward_direction = -glm::dvec3(face_cross / face_normal_length);
			}

			const glm::dvec3 first_sample_position = triangle_center + inward_direction * 0.5;
			const double first_sample_density = world.getPlanetSystem().getPlanetDensity(
				job.planet_id, first_sample_position, PlanetTerrainMode::cave_field_with_edits);
			if(first_sample_density > 1e-5)
			{
				return world.getPlanetSystem().getPlanetMaterial(
					job.planet_id, first_sample_position, PlanetTerrainMode::cave_field_with_edits);
			}

			const double gradient_step = std::max(0.25, job.voxel_size * 0.125);
			const glm::dvec3 gradient_offset_x(gradient_step, 0.0, 0.0);
			const glm::dvec3 gradient_offset_y(0.0, gradient_step, 0.0);
			const glm::dvec3 gradient_offset_z(0.0, 0.0, gradient_step);
			glm::dvec3 inward_gradient(
				world.getPlanetSystem().getPlanetDensity(job.planet_id, first_sample_position + gradient_offset_x,
					PlanetTerrainMode::cave_field_with_edits)
				- world.getPlanetSystem().getPlanetDensity(job.planet_id, first_sample_position - gradient_offset_x,
					PlanetTerrainMode::cave_field_with_edits),
				world.getPlanetSystem().getPlanetDensity(job.planet_id, first_sample_position + gradient_offset_y,
					PlanetTerrainMode::cave_field_with_edits)
				- world.getPlanetSystem().getPlanetDensity(job.planet_id, first_sample_position - gradient_offset_y,
					PlanetTerrainMode::cave_field_with_edits),
				world.getPlanetSystem().getPlanetDensity(job.planet_id, first_sample_position + gradient_offset_z,
					PlanetTerrainMode::cave_field_with_edits)
				- world.getPlanetSystem().getPlanetDensity(job.planet_id, first_sample_position - gradient_offset_z,
					PlanetTerrainMode::cave_field_with_edits));
			const double gradient_length = glm::length(inward_gradient);
			if(gradient_length > 1e-9)
			{
				inward_gradient /= gradient_length;
			}
			else if(face_normal_length > 1e-9f)
			{
				inward_gradient = inward_direction;
			}
			else
			{
				return default_materials::void_material;
			}

			const double maximum_search_distance = std::clamp(job.voxel_size * 2.0, 2.0, 8.0);
			for(uint8 probe = 0; probe < 5; probe++)
			{
				const double probe_distance = std::min(0.5 * static_cast<double>(1U << probe), maximum_search_distance);
				const glm::dvec3 probe_position = first_sample_position + inward_gradient * probe_distance;
				const double probe_density = world.getPlanetSystem().getPlanetDensity(
					job.planet_id, probe_position, PlanetTerrainMode::cave_field_with_edits);
				if(probe_density > 1e-5)
				{
					return world.getPlanetSystem().getPlanetMaterial(
						job.planet_id, probe_position, PlanetTerrainMode::cave_field_with_edits);
				}
				if(probe_distance >= maximum_search_distance)
				{
					break;
				}
			}
			return default_materials::void_material;
		}

	/**
	 * @brief Generates a planet terrain node and assigns each surface triangle its material.
	 * @param job Generation identity, settings, edits, node bounds, and output arrays.
	 * The arrays may remain empty when the sampled field contains no surface in this node.
	 * This task-side function does not allocate World resources or upload a mesh.
	 */
		void generatePlanetTerrainNodeMesh(World& world, MeshGenerationJob& job)
		{
			/**
			 * @brief Measures the duration of the enclosing profiler scope.
			 */
			DSE_WATCH();
			const PlanetData* planet = world.getPlanetSystem().findPlanet(job.planet_id);
			if(planet == nullptr || planet->terrain_revision != job.terrain_revision) return;
			generatePlanetNodeGeometry(world, job);
			smoothPlanetTerrainNodeMesh(world, job);

			const size_t triangle_count = job.triangle_point_indices.size() / 3;
			job.triangle_material_ids.reserve(triangle_count);
			for(size_t triangle = 0; triangle < triangle_count; triangle++)
			{
				const size_t first_index = triangle * 3;
				const vec3 a = job.point_positions[job.triangle_point_indices[first_index]];
				const vec3 b = job.point_positions[job.triangle_point_indices[first_index + 1]];
				const vec3 c = job.point_positions[job.triangle_point_indices[first_index + 2]];
				job.triangle_material_ids.push(getPlanetTerrainTriangleMaterial(world, job, a, b, c));
			}
		}
	}
}

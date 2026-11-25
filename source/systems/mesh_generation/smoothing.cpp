#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include <danikk_space_engine/systems/mesh_generation/internal.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine::mesh_generation_internal
{
	/**
	 * @brief Smooths an existing terrain mesh with boundary-preserving Taubin passes.
	 * @param world Supplies the edited cave field used to project moved vertices back onto the surface.
	 * @param job Contains the indexed mesh and the node bounds used by terrain sampling.
	 * The filter moves existing vertices only. Vertices on node faces remain fixed so adjacent
	 * nodes retain matching borders; interior vertices are projected back toward the zero-density
	 * surface after smoothing to limit disagreement with terrain queries and collision.
	 */
	void smoothPlanetTerrainNodeMesh(World& world, MeshGenerationJob& job)
	{
		const size_t vertex_count = job.point_positions.size();
		const size_t triangle_count = job.triangle_point_indices.size() / 3;
		if(vertex_count < 4 || triangle_count == 0)
		{
			return;
		}

		std::vector<std::pair<uint32, uint32>> edges;
		edges.reserve(triangle_count * 3);
		for(size_t triangle = 0; triangle < triangle_count; triangle++)
		{
			const size_t triangle_offset = triangle * 3;
			const uint32 triangle_vertices[3]{
				job.triangle_point_indices[triangle_offset],
				job.triangle_point_indices[triangle_offset + 1],
				job.triangle_point_indices[triangle_offset + 2]};
			for(uint8 edge = 0; edge < 3; edge++)
			{
				const uint32 first = triangle_vertices[edge];
				const uint32 second = triangle_vertices[(edge + 1) % 3];
				edges.emplace_back(std::min(first, second), std::max(first, second));
			}
		}
		std::sort(edges.begin(), edges.end());
		edges.erase(std::unique(edges.begin(), edges.end()), edges.end());

		std::vector<size_t> neighbor_offsets(vertex_count + 1, 0);
		for(const std::pair<uint32, uint32>& edge : edges)
		{
			neighbor_offsets[edge.first + 1]++;
			neighbor_offsets[edge.second + 1]++;
		}
		for(size_t vertex = 1; vertex <= vertex_count; vertex++)
		{
			neighbor_offsets[vertex] += neighbor_offsets[vertex - 1];
		}

		std::vector<uint32> neighbors(edges.size() * 2);
		std::vector<size_t> neighbor_write_offsets(neighbor_offsets.begin(), neighbor_offsets.end());
		for(const std::pair<uint32, uint32>& edge : edges)
		{
			neighbors[neighbor_write_offsets[edge.first]++] = edge.second;
			neighbors[neighbor_write_offsets[edge.second]++] = edge.first;
		}

		const double boundary_epsilon = std::max(1e-4, job.voxel_size * 1e-4);
		const double sampled_node_width = std::ceil(job.node_width / job.voxel_size) * job.voxel_size;
		std::vector<uint8> fixed_vertices(vertex_count, 0);
		std::vector<vec3> positions(job.point_positions.begin(), job.point_positions.end());
		std::vector<vec3> next_positions(vertex_count);
		for(size_t vertex = 0; vertex < vertex_count; vertex++)
		{
			const vec3& position = positions[vertex];
			fixed_vertices[vertex] =
				std::abs(position.x) <= boundary_epsilon
				|| std::abs(position.y) <= boundary_epsilon
				|| std::abs(position.z) <= boundary_epsilon
				|| std::abs(position.x - sampled_node_width) <= boundary_epsilon
				|| std::abs(position.y - sampled_node_width) <= boundary_epsilon
				|| std::abs(position.z - sampled_node_width) <= boundary_epsilon;
		}

		constexpr uint8 taubin_iterations = 4;
		constexpr float smoothing_lambda = 0.5f;
		constexpr float smoothing_mu = -0.53f;
		for(uint8 iteration = 0; iteration < taubin_iterations; iteration++)
		{
			for(uint8 pass = 0; pass < 2; pass++)
			{
				const float coefficient = pass == 0 ? smoothing_lambda : smoothing_mu;
				for(size_t vertex = 0; vertex < vertex_count; vertex++)
				{
					const size_t neighbor_count = neighbor_offsets[vertex + 1] - neighbor_offsets[vertex];
					if(fixed_vertices[vertex] != 0 || neighbor_count == 0)
					{
						next_positions[vertex] = positions[vertex];
						continue;
					}
					vec3 neighbor_average(0.0f);
					for(size_t neighbor = neighbor_offsets[vertex]; neighbor < neighbor_offsets[vertex + 1]; neighbor++)
					{
						neighbor_average += positions[neighbors[neighbor]];
					}
					neighbor_average /= static_cast<float>(neighbor_count);
					next_positions[vertex] = positions[vertex]
						+ (neighbor_average - positions[vertex]) * coefficient;
				}
				positions.swap(next_positions);
			}
		}

		std::vector<vec3> vertex_normals(vertex_count, vec3(0.0f));
		for(size_t triangle = 0; triangle < triangle_count; triangle++)
		{
			const size_t triangle_offset = triangle * 3;
			const uint32 first = job.triangle_point_indices[triangle_offset];
			const uint32 second = job.triangle_point_indices[triangle_offset + 1];
			const uint32 third = job.triangle_point_indices[triangle_offset + 2];
			const vec3 face_normal = glm::cross(positions[second] - positions[first], positions[third] - positions[first]);
			vertex_normals[first] += face_normal;
			vertex_normals[second] += face_normal;
			vertex_normals[third] += face_normal;
		}

		const double maximum_projection_step = job.voxel_size * 0.5;
		for(size_t vertex = 0; vertex < vertex_count; vertex++)
		{
			if(fixed_vertices[vertex] != 0)
			{
				continue;
			}
			const float normal_length = glm::length(vertex_normals[vertex]);
			if(normal_length <= 1e-9f)
			{
				continue;
			}
			const glm::dvec3 outward_normal = glm::dvec3(vertex_normals[vertex] / normal_length);
			glm::dvec3 position = job.node_minimum + glm::dvec3(positions[vertex]);
			for(uint8 projection_iteration = 0; projection_iteration < 2; projection_iteration++)
			{
				const double density = world.getPlanetSystem().getPlanetDensity(
					job.planet_id, position, PlanetTerrainMode::cave_field_with_edits);
				position += outward_normal * std::clamp(density, -maximum_projection_step, maximum_projection_step);
			}
			positions[vertex] = vec3(position - job.node_minimum);
		}

		for(size_t vertex = 0; vertex < vertex_count; vertex++)
		{
			job.point_positions[vertex] = positions[vertex];
		}
	}
}

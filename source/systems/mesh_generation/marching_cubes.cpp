#include <algorithm>
#include <cmath>

#include <danikk_space_engine/math/utility.h>
#include <danikk_space_engine/systems/mesh_generation/internal.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/planet/system.h>

#include "marching_cubes_tables.h"

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint64 empty_edge_key = static_cast<uint64>(-1);

		uint32 getMarchingCubesLatticePointId(size_t points_per_axis, size_t x, size_t y, size_t z)
		{
			return static_cast<uint32>((z * points_per_axis + y) * points_per_axis + x);
		}

		glm::dvec3 getMarchingCubesLatticePointPosition(const MeshGenerationJob& job,
			size_t x, size_t y, size_t z)
		{
			return job.node_minimum + glm::dvec3(
				static_cast<double>(x) * job.voxel_size,
				static_cast<double>(y) * job.voxel_size,
				static_cast<double>(z) * job.voxel_size);
		}

		uint32 getMarchingCubesEdgeVertex(MeshGenerationJob& job, uint32 first_id, uint32 second_id,
			const glm::dvec3& first_position, const glm::dvec3& second_position,
			double first_density, double second_density, DynamicArray<uint64>& edge_keys,
			DynamicArray<uint32>& edge_values, size_t edge_cache_mask)
		{
			const uint64 key = math::edgeKey(first_id, second_id);
			uint64 hash = key;
			hash ^= hash >> 33;
			hash *= 0xff51afd7ed558ccdULL;
			hash ^= hash >> 33;
			hash *= 0xc4ceb9fe1a85ec53ULL;
			hash ^= hash >> 33;
			size_t slot_index = static_cast<size_t>(hash) & edge_cache_mask;
			while(edge_keys[slot_index] != empty_edge_key && edge_keys[slot_index] != key)
			{
				slot_index = (slot_index + 1) & edge_cache_mask;
			}
			if(edge_keys[slot_index] == key)
			{
				return edge_values[slot_index];
			}

			const double density_delta = first_density - second_density;
			const double interpolation = std::clamp(
				std::abs(density_delta) > 1e-12 ? first_density / density_delta : 0.5,
				0.0, 1.0);
			const glm::dvec3 position = glm::mix(first_position, second_position, interpolation);
			const uint32 vertex_index = static_cast<uint32>(job.point_positions.size());
			job.point_positions.push(vec3(position - job.node_minimum));
			edge_keys[slot_index] = key;
			edge_values[slot_index] = vertex_index;
			return vertex_index;
		}

		void appendMarchingCubesTriangle(MeshGenerationJob& job, uint32 first, uint32 second,
			uint32 third, const glm::dvec3& outward)
		{
			const vec3 first_position = job.point_positions[first];
			const vec3 second_position = job.point_positions[second];
			const vec3 third_position = job.point_positions[third];
			if(glm::dot(glm::cross(second_position - first_position, third_position - first_position),
				vec3(outward)) < 0.0f)
			{
				std::swap(second, third);
			}
			job.triangle_point_indices.push(first);
			job.triangle_point_indices.push(second);
			job.triangle_point_indices.push(third);
		}
	}

	namespace mesh_generation_internal
	{
		/**
		 * @brief Extracts the zero-density surface by polygonizing each sampled cube.
		 * @param world Supplies the same planet density field used by the tetrahedra generator.
		 * @param job Contains the node bounds, grid spacing, and generated mesh arrays.
		 * The cube lookup data uses the modified Marching Cubes cases from the Transvoxel
		 * regular-cell tables. Vertices are shared through a node-local edge cache so adjacent
		 * cells produce a welded mesh. This function only fills CPU-side geometry arrays.
		 */
		void generatePlanetTerrainNodeMarchingCubes(World& world, MeshGenerationJob& job)
		{
			const size_t cells_per_axis = static_cast<size_t>(std::ceil(job.node_width / job.voxel_size));
			const size_t points_per_axis = cells_per_axis + 1;
			const size_t lattice_point_count = points_per_axis * points_per_axis * points_per_axis;
			DynamicArray<double> densities;
			densities.resize(lattice_point_count);
			for(size_t z = 0; z < points_per_axis; z++)
			{
				for(size_t y = 0; y < points_per_axis; y++)
				{
					for(size_t x = 0; x < points_per_axis; x++)
					{
						const uint32 point_id = getMarchingCubesLatticePointId(points_per_axis, x, y, z);
						const glm::dvec3 position = getMarchingCubesLatticePointPosition(job, x, y, z);
						densities[point_id] = world.getPlanetSystem().getPlanetDensity(job.planet_id, position, PlanetTerrainMode::cave_field_with_edits);
					}
				}
			}

			if(job.planet_mesh_generator == PlanetMeshGenerator::transvoxel)
			{
				generatePlanetTerrainTransitions(world, job, densities, cells_per_axis);
			}

			const size_t cell_count = cells_per_axis * cells_per_axis * cells_per_axis;
			const size_t edge_cache_size = math::nextPowerOfTwo(std::max<size_t>(64, cell_count * 32));
			DynamicArray<uint64> edge_keys;
			edge_keys.resize(edge_cache_size, empty_edge_key);
			DynamicArray<uint32> edge_values;
			edge_values.resize(edge_cache_size, 0);
			const size_t edge_cache_mask = edge_cache_size - 1;

			constexpr uint8 cube_corner_offsets[8][3]{
				{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0},
				{0, 0, 1}, {1, 0, 1}, {0, 1, 1}, {1, 1, 1}};
			job.point_positions.reserve(cell_count * 8);
			job.triangle_point_indices.reserve(cell_count * 15);
			for(size_t z = 0; z < cells_per_axis; z++)
			{
				for(size_t y = 0; y < cells_per_axis; y++)
				{
					for(size_t x = 0; x < cells_per_axis; x++)
					{
						uint32 corner_ids[8];
						double corner_densities[8];
						glm::dvec3 corner_positions[8];
						uint8 case_index = 0;
						glm::dvec3 inside_center(0.0);
						glm::dvec3 outside_center(0.0);
						uint8 inside_count = 0;
						uint8 outside_count = 0;
						for(uint8 corner = 0; corner < 8; corner++)
						{
							const size_t point_x = x + cube_corner_offsets[corner][0];
							const size_t point_y = y + cube_corner_offsets[corner][1];
							const size_t point_z = z + cube_corner_offsets[corner][2];
							const uint32 point_id = getMarchingCubesLatticePointId(points_per_axis, point_x, point_y, point_z);
							corner_ids[corner] = point_id;
							corner_densities[corner] = densities[point_id];
							corner_positions[corner] = getMarchingCubesLatticePointPosition(job, point_x, point_y, point_z);
							if(corner_densities[corner] >= 0.0)
							{
								case_index |= static_cast<uint8>(1U << corner);
								inside_center += corner_positions[corner];
								inside_count++;
							}
							else
							{
								outside_center += corner_positions[corner];
								outside_count++;
							}
						}

						if(case_index == 0 || case_index == 0xff)
						{
							continue;
						}

						const uint8 cell_class = marching_cubes_tables::regular_cell_classes[case_index];
						const uint8 geometry_counts = marching_cubes_tables::regular_cell_geometry_counts[cell_class];
						const uint8 vertex_count = geometry_counts >> 4;
						const uint8 triangle_count = geometry_counts & 0x0f;
						uint32 cell_vertex_ids[12];
						for(uint8 vertex = 0; vertex < vertex_count; vertex++)
						{
							const uint8 endpoints = marching_cubes_tables::regular_vertex_edge_endpoints[case_index][vertex];
							const uint8 first_corner = endpoints >> 4;
							const uint8 second_corner = endpoints & 0x0f;
							cell_vertex_ids[vertex] = getMarchingCubesEdgeVertex(job,
								corner_ids[first_corner], corner_ids[second_corner],
								corner_positions[first_corner], corner_positions[second_corner],
								corner_densities[first_corner], corner_densities[second_corner],
								edge_keys, edge_values, edge_cache_mask);
						}

						inside_center /= static_cast<double>(inside_count);
						outside_center /= static_cast<double>(outside_count);
						const glm::dvec3 outward = outside_center - inside_center;
						const uint8* triangle_indices = marching_cubes_tables::regular_cell_triangle_indices[cell_class];
						for(uint8 triangle = 0; triangle < triangle_count; triangle++)
						{
							const uint8 first = triangle_indices[triangle * 3];
							const uint8 second = triangle_indices[triangle * 3 + 1];
							const uint8 third = triangle_indices[triangle * 3 + 2];
							appendMarchingCubesTriangle(job, cell_vertex_ids[first], cell_vertex_ids[second], cell_vertex_ids[third], outward);
						}
					}
				}
			}
		}
	}
}

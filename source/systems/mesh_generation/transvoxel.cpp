#include <algorithm>
#include <cmath>

#include <danikk_space_engine/systems/mesh_generation/internal.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>

#include "transvoxel_tables.h"

namespace danikk_space_engine::mesh_generation_internal
{
	void generatePlanetTerrainTransitions(World& world, MeshGenerationJob& job, const DynamicArray<double>& regular_densities, size_t cells_per_axis)
	{
		const PlanetSystem& planet_system = world.getPlanetSystem();
		const size_t fine_points = cells_per_axis * 2 + 1;
		const size_t regular_points = cells_per_axis + 1;
		const double fine_step = job.voxel_size * 0.5;
		const double transition_width = job.voxel_size * 0.25;
		constexpr uint8 case_corner_order[9] = {0, 1, 2, 5, 8, 7, 6, 3, 4};
		constexpr uint8 coarse_corners[4] = {0, 2, 6, 8};
		DynamicArray<double> face_densities;
		face_densities.resize(fine_points * fine_points);
		for(uint8 face = 0; face < 6; ++face)
		{
			auto& [positions, indices, materials] = job.transition_geometry[face];
			const uint8 axis = face / 2;
			const bool high_face = (face & 1) != 0;
			const uint8 u_axis = (axis + (high_face ? 2 : 1)) % 3;
			const uint8 v_axis = (axis + (high_face ? 1 : 2)) % 3;
			const double face_coordinate = high_face ? job.node_width : 0.0;
			const double inward = high_face ? -transition_width : transition_width;
			for(size_t v = 0; v < fine_points; ++v)
			{
				for(size_t u = 0; u < fine_points; ++u)
				{
					double density;
					if((u & 1) == 0 && (v & 1) == 0)
					{
						size_t lattice[3];
						lattice[axis] = high_face ? cells_per_axis : 0;
						lattice[u_axis] = u / 2;
						lattice[v_axis] = v / 2;
						density = regular_densities[(lattice[2] * regular_points + lattice[1]) * regular_points + lattice[0]];
					}
					else
					{
						glm::dvec3 position;
						position[axis] = face_coordinate;
						position[u_axis] = static_cast<double>(u) * fine_step;
						position[v_axis] = static_cast<double>(v) * fine_step;
						density = planet_system.getPlanetDensity(job.planet_id, job.node_minimum + position, PlanetTerrainMode::cave_field_with_edits);
					}
					face_densities[v * fine_points + u] = density;
				}
			}
			for(size_t v = 0; v + 2 < fine_points; v += 2)
			{
				for(size_t u = 0; u + 2 < fine_points; u += 2)
				{
					double densities[13];
					glm::dvec3 corners[13];
					for(uint8 corner = 0; corner < 9; ++corner)
					{
						const size_t x = u + corner % 3;
						const size_t y = v + corner / 3;
						densities[corner] = face_densities[y * fine_points + x];
						corners[corner][axis] = face_coordinate;
						corners[corner][u_axis] = static_cast<double>(x) * fine_step;
						corners[corner][v_axis] = static_cast<double>(y) * fine_step;
					}
					uint16 cell_case = 0;
					for(uint8 bit = 0; bit < 9; ++bit)
					{
						if(densities[case_corner_order[bit]] >= 0.0)
						{
							cell_case |= static_cast<uint16>(1U << bit);
						}
					}
					if(cell_case == 0 || cell_case == 511)
					{
						continue;
					}
					for(uint8 i = 0; i < 4; ++i)
					{
						const uint8 corner = coarse_corners[i];
						densities[9 + i] = densities[corner];
						corners[9 + i] = corners[corner];
						corners[9 + i][axis] += inward;
					}

					const uint8 cell_class = transvoxel_tables::transitionCellClass[cell_case];
					const uint8* cell = transvoxel_tables::transitionCellData[cell_class & 0x7f];
					const uint32 first_vertex = static_cast<uint32>(positions.size());
					for(uint8 vertex = 0; vertex < (cell[0] >> 4); ++vertex)
					{
						const uint16 edge = transvoxel_tables::transitionVertexData[cell_case][vertex];
						const uint8 a = (edge >> 4) & 0xf;
						const uint8 b = edge & 0xf;
						const double delta = densities[a] - densities[b];
						const double t = std::abs(delta) > 1e-12 ? std::clamp(densities[a] / delta, 0.0, 1.0) : 0.5;
						positions.push(vec3(glm::mix(corners[a], corners[b], t)));
					}
					const bool reverse = (cell_class & 0x80) != 0;
					for(uint8 triangle = 0; triangle < (cell[0] & 0xf); ++triangle)
					{
						const uint8* triangle_vertices = cell + 1 + triangle * 3;
						const uint32 a = first_vertex + triangle_vertices[0];
						const uint32 b = first_vertex + triangle_vertices[reverse ? 2 : 1];
						const uint32 c = first_vertex + triangle_vertices[reverse ? 1 : 2];
						indices.push(a);
						indices.push(b);
						indices.push(c);
						glm::dvec3 center = (glm::dvec3(positions[a]) + glm::dvec3(positions[b]) + glm::dvec3(positions[c])) / 3.0;
						center[axis] = face_coordinate;
						materials.push(planet_system.getPlanetMaterial(job.planet_id, job.node_minimum + center, PlanetTerrainMode::heightmap_with_edits));
					}
				}
			}
		}
	}
}

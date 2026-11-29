#pragma once

#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>

namespace danikk_space_engine::mesh_generation_internal
{
	void generateMesh(World& world, MeshGenerationJob& job);
	void generatePlanetNodeGeometry(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainNodeMesh(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainNodeMarchingTetrahedra(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainNodeMarchingCubes(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainTransitions(World& world, MeshGenerationJob& job, const DynamicArray<double>& regular_densities, size_t cells_per_axis);
	void generateBuildPartMesh(World& world, MeshGenerationJob& job);

}

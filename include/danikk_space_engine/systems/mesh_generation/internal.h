#pragma once

#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>

namespace danikk_space_engine::mesh_generation_internal
{
	void generateMesh(World& world, MeshGenerationJob& job);
	void generatePlanetNodeGeometry(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainNodeMesh(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainNodeMarchingTetrahedra(World& world, MeshGenerationJob& job);
	void generatePlanetTerrainNodeMarchingCubes(World& world, MeshGenerationJob& job);
	void generateBuildPartMesh(World& world, MeshGenerationJob& job);

}

#include <cmath>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>

namespace danikk_space_engine
{
	uint8 PlanetRenderData::getCurrentTerrainDepth() const
	{
		return getTerrainDepth(streaming_height);
	}

	uint8 PlanetRenderData::getTerrainDepth(double height) const
	{
		const double minimum_height = terrain_tree.minimum_node_width;
		const double maximum_height = std::ldexp(1.0,
			static_cast<int>(terrain_tree.root_side_exponent));
		const double clamped_height = glm::clamp(height, minimum_height, maximum_height);
		const uint32 height_exponent = static_cast<uint32>(std::ceil(std::log2(clamped_height)));
		const int32 depth = static_cast<int32>(terrain_tree.root_side_exponent)
			- static_cast<int32>(height_exponent);
		return static_cast<uint8>(glm::clamp(depth, 0,
			static_cast<int32>(terrain_tree.maximum_depth)));
	}

	glm::dvec3 PlanetRenderData::getTerrainCoverageAnchor() const
	{
		glm::dvec3 anchor = streaming_camera_position;
		if(streaming_height >= 0.0)
		{
			const double camera_radius = glm::length(streaming_camera_position);
			if(camera_radius > 1e-9)
			{
				anchor *= (camera_radius - streaming_height) / camera_radius;
			}
		}
		return anchor;
	}

}

#include <algorithm>
#include <cmath>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/terrain_tree.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	double PlanetTerrainTree::getTargetHalfExtent(const glm::dvec3& camera_position,
		double detail_scale, const glm::dvec3& center) const
	{
		const double distance = glm::length(camera_position - center);
		const double minimum = minimum_node_width * 0.5;
		return std::clamp(minimum + detail_scale * distance, minimum, 262144.0);
	}

	void PlanetTerrainTree::updateRenderWindow(const glm::dvec3& camera_position, double height,
		const PlanetSettings& settings, glm::dvec3& render_window_minimum,
		glm::dvec3& render_window_maximum)
	{
		const double root_half_extent = initial_root_half_extent;
		const glm::dvec3 root_minimum(-root_half_extent);
		const glm::dvec3 root_maximum(root_half_extent);
		glm::dvec3 anchor = camera_position;
		double half_window_extent = 384.0;
		if(height >= 0.0)
		{
			const double camera_distance = glm::length(camera_position);
			if(camera_distance > 1e-9)
				anchor *= (camera_distance - height) / camera_distance;
			const double horizon_distance = std::sqrt(glm::max(0.0,
				(camera_distance - settings.radius) * (camera_distance + settings.radius)));
			half_window_extent = glm::max(192.0, horizon_distance + 192.0);
		}
		for(uint8 axis = 0; axis < 3; ++axis)
		{
			render_window_minimum[axis] = glm::max(root_minimum[axis],
				anchor[axis] - half_window_extent);
			render_window_maximum[axis] = glm::min(root_maximum[axis],
				anchor[axis] + half_window_extent);
		}
	}

	bool PlanetTerrainNode::isInTerrainRenderRegion(const glm::dvec3& render_window_minimum,
		const glm::dvec3& render_window_maximum, const glm::dvec3& camera_position,
		double height, const PlanetSettings& settings) const
	{
		if(!intersectsBounds(render_window_minimum, render_window_maximum))
		{
			return false;
		}
		const double node_radius = half_extent * 1.7320508075688772;
		const double center_distance = glm::length(center);
		const double minimum_radius = glm::max(0.0, center_distance - node_radius);
		const double maximum_radius = center_distance + node_radius;
		const bool surface_intersection = height >= 0.0
			&& maximum_radius >= settings.radius - 25000.0
			&& minimum_radius <= settings.radius + 15000.0;
		const glm::dvec3 to_node = center - camera_position;
		const double distance = glm::length(to_node);
		const bool local_cave_intersection = height < 0.0
			&& distance <= node_radius + 384.0;
		if(!surface_intersection && !local_cave_intersection)
		{
			return false;
		}

		if(surface_intersection && height > 0.0 && center_distance > 1.0)
		{
			const double camera_distance = glm::length(camera_position);
			if(camera_distance > settings.radius + 1.0)
			{
				const double horizon_cosine = settings.radius / camera_distance;
				const glm::dvec3 camera_direction = camera_position / camera_distance;
				const glm::dvec3 node_direction = center / center_distance;
				const double angular_radius = std::min(1.0, node_radius / center_distance);
				if(glm::dot(camera_direction, node_direction) + angular_radius < horizon_cosine)
				{
					return false;
				}
			}
		}
		return true;
	}

	bool PlanetTerrainTree::isSurfaceOnly(const PlanetTerrainNode& node,
		double planet_radius) const
	{
		return node.intersectsSurfaceBand(planet_radius, 25000.0, 15000.0);
	}

	bool PlanetTerrainTree::isInRenderCoverage(const PlanetTerrainNode& node,
		const glm::dvec3& anchor, uint8 target_depth, uint8 diameter,
		uint8 center_cutout_diameter) const
	{
		if(node.depth > target_depth || target_depth - node.depth > 5)
		{
			return false;
		}
		if(diameter == 0)
		{
			return false;
		}
		const double node_width = node.half_extent * 2.0;
		const double outer_half_extent = static_cast<double>(diameter) * node_width * 0.5;
		const double inner_half_extent = static_cast<double>(center_cutout_diameter)
			* node_width * 0.5;
		for(uint8 axis = 0; axis < 3; ++axis)
		{
			if(std::abs(node.center[axis] - anchor[axis]) > outer_half_extent)
			{
				return false;
			}
		}

		if(node.depth == target_depth || center_cutout_diameter == 0)
		{
			return true;
		}
		bool center_cutout_contains_node_center = true;
		for(uint8 axis = 0; axis < 3; ++axis)
		{
			if(std::abs(node.center[axis] - anchor[axis]) > inner_half_extent)
			{
				center_cutout_contains_node_center = false;
				break;
			}
		}
		return !center_cutout_contains_node_center;
	}

	bool PlanetTerrainTree::intersectsTerrainCoverage(const PlanetTerrainNode& node,
		const glm::dvec3& anchor, uint8 target_depth, uint8 diameter) const
	{
		if(diameter == 0 || node.depth >= target_depth)
		{
			return false;
		}
		const uint8 minimum_coverage_depth = target_depth > 5
			? static_cast<uint8>(target_depth - 5) : 0;
		const uint8 first_descendant_coverage_depth = static_cast<uint8>(node.depth + 1);
		const uint8 first_coverage_depth = glm::max(minimum_coverage_depth,
			first_descendant_coverage_depth);
		for(uint8 coverage_depth = first_coverage_depth; coverage_depth <= target_depth;
			++coverage_depth)
		{
			const double coverage_node_width = std::ldexp(
				initial_root_half_extent * 2.0, -static_cast<int>(coverage_depth));
			const double coverage_half_extent = static_cast<double>(diameter)
				* coverage_node_width * 0.5;
			bool intersects_level_coverage = true;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				const double coverage_minimum = anchor[axis] - coverage_half_extent;
				const double coverage_maximum = anchor[axis] + coverage_half_extent;
				const double node_minimum = node.center[axis] - node.half_extent;
				const double node_maximum = node.center[axis] + node.half_extent;
				if(node_maximum < coverage_minimum || node_minimum > coverage_maximum)
				{
					intersects_level_coverage = false;
					break;
				}
			}
			if(intersects_level_coverage)
			{
				return true;
			}
		}
		return false;
	}

	void PlanetTerrainTree::calculateStreamingDetailScale(const glm::dvec3& camera_position, double height,
		const PlanetSettings& settings, glm::dvec3& render_window_minimum,
		glm::dvec3& render_window_maximum, double& detail_scale,
		size_t& target_node_count, size_t& detail_scale_adjustments)
	{
		DSE_WATCH();
		detail_scale = height < 0.0 ? 0.01 : 0.015;
		target_node_count = 0;
		detail_scale_adjustments = 0;
		updateRenderWindow(camera_position, height, settings,
			render_window_minimum, render_window_maximum);
		target_node_count = 0;
		countTargetNodesRecursive(glm::dvec3(0.0), initial_root_half_extent, 0,
			camera_position, height, settings, detail_scale, render_window_minimum,
			render_window_maximum, target_node_count);
		while(target_node_count > maximum_target_nodes && detail_scale_adjustments < 32)
		{
			detail_scale *= 1.5;
			detail_scale_adjustments++;
			updateRenderWindow(camera_position, height, settings,
				render_window_minimum, render_window_maximum);
			target_node_count = 0;
			countTargetNodesRecursive(glm::dvec3(0.0), initial_root_half_extent, 0,
				camera_position, height, settings, detail_scale, render_window_minimum,
				render_window_maximum, target_node_count);
		}
	}

	size_t PlanetTerrainTree::countTargetNodesRecursive(const glm::dvec3& center,
		double half_extent, uint8 depth, const glm::dvec3& camera_position,
		double height, const PlanetSettings& settings, double detail_scale,
		const glm::dvec3& render_window_minimum,
		const glm::dvec3& render_window_maximum, size_t& total) const
	{
		PlanetTerrainNode candidate;
		candidate.center = center;
		candidate.half_extent = half_extent;
		if(!candidate.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
			camera_position, height, settings)) return 0;
		if(half_extent <= getTargetHalfExtent(camera_position, detail_scale, center)
			|| depth >= maximum_depth)
		{
			if(++total > maximum_target_nodes)
			{
				return maximum_target_nodes + 1;
			}
			return 1;
		}

		const double child_half_extent = half_extent * 0.5;
		size_t count = 0;
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			const glm::dvec3 child_center = center + glm::dvec3(
				(child_index & 1) ? child_half_extent : -child_half_extent,
				(child_index & 2) ? child_half_extent : -child_half_extent,
				(child_index & 4) ? child_half_extent : -child_half_extent);
			count += countTargetNodesRecursive(child_center, child_half_extent,
				static_cast<uint8>(depth + 1), camera_position, height, settings,
				detail_scale, render_window_minimum, render_window_maximum, total);
			if(count > maximum_target_nodes)
			{
				return count;
			}
		}
		return count;
	}

}

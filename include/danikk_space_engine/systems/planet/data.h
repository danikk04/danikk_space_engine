#pragma once

#include <danikk_framework/dynamic_sparse_array.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <limits>
#include <mutex>

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/octree.h>
#include <danikk_space_engine/fwd.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/generation/earth.h>
#include <danikk_space_engine/systems/planet/edit.h>
#include <danikk_space_engine/systems/planet/iterator.h>

namespace danikk_space_engine
{
	namespace planet_settings_ids
	{
		inline constexpr PlanetSettingsId earth = 0;
		inline constexpr PlanetSettingsId test = 1;
		inline constexpr PlanetSettingsId count = 2;
	}

	inline constexpr double planet_voxel_size = 2.0;

	/// @brief Independent salts used to derive Earth terrain noise streams from a planet seed.
	struct EarthTerrainNoiseSalts
	{
		uint64 continents;
		uint64 continental_regions;
		uint64 coastline;
		uint64 mountain_mask;
		uint64 mountain_ridges;
		uint64 mountain_foothills;
		uint64 surface_detail_coarse;
		uint64 surface_detail_medium;
		uint64 surface_detail_fine;
		/// @brief Noise salt that varies the elevation threshold for exposed alpine rock.
		uint64 high_altitude_rock;
	};

	/// @brief Immutable settings used when creating a PlanetData instance.
	struct PlanetSettings
	{
		const char* system_name;
		double radius;
		double core_radius;
		double surface_gravity;
		/// @brief RGB color of the atmosphere near the planet surface.
		glm::vec3 atmosphere_color;
		/// @brief Height above the surface where the atmosphere fades completely to space.
		double atmosphere_height;
		uint64 noise_seed;
		/// @brief Radius used to scale the generator's noise coordinates and feature amplitudes.
		double terrain_noise_reference_radius;
		/// @brief Expected maximum relief at the reference radius, used to bound terrain raycasts.
		double maximum_terrain_relief;
		/// @brief Per-layer salts for the Earth terrain generator.
		EarthTerrainNoiseSalts earth_noise_salts;
	};

	/// @brief Controls terrain edits; cave noise is temporarily disabled for all modes.
	enum class PlanetTerrainMode : uint8
	{
		heightmap, ///< Procedural surface only; excludes caves and terrain edits.
		heightmap_with_edits, ///< Procedural surface plus terrain edits; excludes caves.
		cave_field, ///< Procedural terrain mode without terrain edits; cave contribution is disabled.
		cave_field_with_edits ///< Terrain edits are included; cave contribution is disabled.
	};

	/// @brief Spatial node of the planet's terrain-edit octree.
	struct PlanetTerrainEditLocation
	{
		uint32 node_index = static_cast<uint32>(-1);
		size_t entry_index = static_cast<size_t>(-1);
		uint64 order = 0;
	};

	struct PlanetTerrainEditNode : public OctreeNode<uint32>
	{
		DynamicArray<PlanetTerrainEditReference> edits;
	};

	/// @brief Owns all edit records and a spatial octree used to query candidate edits.
	struct PlanetTerrainEdits : public Octree<PlanetTerrainEditNode, uint32>
	{
		static constexpr double initial_root_half_extent = 8388608.0;
		static constexpr double minimum_cell_size = 4.0;
		static constexpr size_t split_edit_threshold = 8;

		danikk_framework::DynamicSparseArray<PlanetTerrainEdit> records;
		/// @brief Active edit IDs in application order, independent of slot reuse.
		DynamicArray<PlanetTerrainEditId> ids;
		DynamicArray<PlanetTerrainEditLocation> locations;
		uint64 next_order = 0;

		PlanetTerrainEditId append(const PlanetTerrainEdit& edit);
		bool remove(PlanetTerrainEditId edit_id);

		/// @brief Returns an allocation-free range of edits affecting one point, in edit order.
		PlanetTerrainEditPointRange iteratePoint(const glm::dvec3& position) const;
		/// @brief Collects active edits whose spheres intersect the closed AABB, in edit order.
		DynamicArray<PlanetTerrainEditReference> collectIntersectingEdits(const glm::dvec3& minimum, const glm::dvec3& maximum) const;
		/// @brief Returns a range of edits whose spheres intersect the bounded ray, in edit order.
		PlanetTerrainEditRayRange iterateRay(const glm::dvec3& origin, const glm::dvec3& direction,
			double maximum_distance) const;
	};

	/// @brief Persistent identity, body reference, settings, and terrain edits for one planet.
	struct PlanetData
	{
		/// @brief Constructs canonical planet data with a reference to immutable settings.
		explicit PlanetData(PlanetSettingsId settings_id)
			: settings_id(settings_id), terrain_generator(settings_id) {}

		/// @brief Stable identifier assigned by PlanetSystem.
		PlanetId id = static_cast<PlanetId>(-1);
		/// @brief WorldBody that owns this planet's authoritative position and rotation.
		WorldBodyId world_body_id = static_cast<WorldBodyId>(-1);
		/// @brief Index into PlanetSystem's immutable settings catalog.
		PlanetSettingsId settings_id = planet_settings_ids::earth;
		/// @brief Procedural generator configured by this planet's settings index; edits remain separate.
		EarthTerrainGenerator terrain_generator;
		/// @brief Current terrain-edit revision. Incremented whenever an edit changes.
		uint64 terrain_revision = 0;
		/// @brief Serializes background terrain sampling against edits to the edit octree.
		mutable std::mutex terrain_edit_mutex;
		/// @brief Owned terrain edits and their spatial index.
		PlanetTerrainEdits terrain_edits;
	};
}

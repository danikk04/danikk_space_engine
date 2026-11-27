#pragma once

#include <glm/glm.hpp>

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	struct PlanetTerrainEdits;

	/** @brief One edit reference held by the octree node containing its full bounds. */
	struct PlanetTerrainEditReference
	{
		PlanetTerrainEditId edit_id = 0;
		uint64 order = 0;
	};

	/** @brief Orders spatially indexed edit references by their insertion order. */
	struct PlanetTerrainEditReferenceOrderLess
	{
		bool operator()(const PlanetTerrainEditReference& left,
			const PlanetTerrainEditReference& right) const;
	};

	struct PlanetTerrainEditPointIterator;
	struct PlanetTerrainEditRayIterator;

	/** @brief Range of edits whose influence spheres contain a queried point. */
	struct PlanetTerrainEditPointRange
	{
		const PlanetTerrainEdits* owner = nullptr;
		glm::dvec3 position = glm::dvec3(0.0);
		danikk_framework::Array<const DynamicArray<PlanetTerrainEditReference>*, 128> sources;

		PlanetTerrainEditPointIterator begin() const;
		PlanetTerrainEditPointIterator end() const;
	};

	/** @brief Iterates point-affecting edits in their original application order. */
	struct PlanetTerrainEditPointIterator
	{
		const PlanetTerrainEditPointRange* range = nullptr;
		danikk_framework::Array<size_t, 128> cursors;
		PlanetTerrainEditId current_edit_id = static_cast<PlanetTerrainEditId>(-1);
		bool is_end = true;

		PlanetTerrainEditPointIterator() = default;
		explicit PlanetTerrainEditPointIterator(const PlanetTerrainEditPointRange* range, bool is_end);
		PlanetTerrainEditId operator*() const;
		PlanetTerrainEditPointIterator& operator++();
		bool operator==(const PlanetTerrainEditPointIterator& other) const;
		bool operator!=(const PlanetTerrainEditPointIterator& other) const;
		void advance();
	};

	/** @brief Range of edits whose influence spheres intersect a bounded ray. */
	struct PlanetTerrainEditRayRange
	{
		const PlanetTerrainEdits* owner = nullptr;
		glm::dvec3 origin = glm::dvec3(0.0);
		glm::dvec3 direction = glm::dvec3(0.0);
		double maximum_distance = 0.0;
		DynamicArray<PlanetTerrainEditReference> candidates;

		PlanetTerrainEditRayIterator begin() const;
		PlanetTerrainEditRayIterator end() const;
	};

	/** @brief Iterates ray-intersecting edits in their original application order. */
	struct PlanetTerrainEditRayIterator
	{
		const PlanetTerrainEditRayRange* range = nullptr;
		size_t candidate_index = 0;
		PlanetTerrainEditId current_edit_id = static_cast<PlanetTerrainEditId>(-1);
		bool is_end = true;

		PlanetTerrainEditRayIterator() = default;
		explicit PlanetTerrainEditRayIterator(const PlanetTerrainEditRayRange* range, bool is_end);
		PlanetTerrainEditId operator*() const;
		PlanetTerrainEditRayIterator& operator++();
		bool operator==(const PlanetTerrainEditRayIterator& other) const;
		bool operator!=(const PlanetTerrainEditRayIterator& other) const;
		void advance();
	};
}

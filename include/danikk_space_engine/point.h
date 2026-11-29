#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/fwd.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/resource_pool.h>

namespace danikk_space_engine
{

	/** @brief Point stored in the double-precision local frame of its owning WorldBody. */
	struct Point
	{
		/** @brief WorldBody whose local frame owns this point, or invalid before attachment. */
		WorldBodyId world_body_id = static_cast<WorldBodyId>(-1);
		/** @brief Slot of this point in WorldBody::point_ids, or invalid before attachment. */
		size_t world_body_point_index = static_cast<size_t>(-1);
		/** @brief Canonical double-precision position in the owning body's local frame. */
		glm::dvec3 body_local_position = glm::dvec3(0.0);
	};

	/** @brief Owns points and their lifetime. */
	class PointData
	{
		/** @brief World whose body membership this data updates. */
		World& world;
		/** @brief Stable-ID pool for point positions. */
		WorldResourcePool<Point, PointId> points{"Point"};

	public:
		/** @brief Binds point lifecycle operations to their owning World. */
		explicit PointData(World& world) : world(world) {}
		/** @brief Creates a default point and returns its ID. */
		PointId createPoint();
		/** @brief Detaches a point from its body and destroys it. */
		void destroyPoint(PointId id);
		/** @brief Checks whether a point ID is active. */
		bool isPointActive(PointId id) const;
		/** @brief Returns active point IDs; invalidated by pool mutations. */
		const DynamicArray<PointId>& getUsedPointIds() const;
		/** @brief Gets a checked active point. */
		Point& getPoint(PointId id);
		/** @brief Gets a checked active point without mutation access. */
		const Point& getPoint(PointId id) const;
		/** @brief Returns allocated point slots, including reusable slots. */
		size_t getPointSlotCount() const;
		/** @brief Destroys active point resources while retaining capacity. */
		void clear();
		/** @brief Destroys active point resources and releases capacity. */
		void release();
	};
}

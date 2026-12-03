#pragma once

namespace danikk_space_engine
{
	/**
	 * @brief Coordinates world state, simulation updates, physics, and geometry queries.
	 *
	 * World coordinates lifecycle, simulation, and rendering calls to the global systems.
	 */
	class World
	{
	public:
		World() = default;
		~World();
		World(const World&) = delete;
		World& operator=(const World&) = delete;

		/**
		 * @brief Executes current unit orders, updates UnitGroup decisions, then runs world physics.
		 *
		 * Bullets, controllers and humans advance before UnitGroup executes stored agent orders,
		 * performs vision/raycast work, and assigns the next orders before PhysicsSystem advances.
		 */
		void tick();

		/**
		 * @brief Draws resident world meshes and render-only overlays.
		 *
		 * World simulation advances in tick(). This method prepares and draws terrain, build objects,
		 * bullets, humans, selection indicators, and previews.
		 */
		void render();

		/**
		 * @brief Resets world state, creates the base scenario, and initializes the terrain renderer.
		 */
		void init();

		/**
		 * @brief Shuts down world subsystems and releases world data.
		 * Call before destroying the graphics context so owned meshes can
		 * release their GPU resources safely.
		 */
		void shutdown();

	};

}

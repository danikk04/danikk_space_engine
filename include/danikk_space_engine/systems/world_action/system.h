#pragma once

#include <danikk_space_engine/systems/world_action/data.h>

namespace danikk_space_engine
{
	/** @brief Owns world-action definitions and dispatches their input and execution callbacks. */
	class WorldActionSystem
	{
		/** @brief World modified or queried by dispatched actions. */
		World& world;

		/** @brief Returns the immutable catalog table and its count, including the empty action. */
		static const WorldActionDefinition* getDefinitions(size_t& count);
		/** @brief Returns the immutable category table and its count. */
		static const WorldActionCategoryDefinition* getCategories(size_t& count);

		static WorldActionResult applyTerrainExtrude(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyTerrainErase(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyCreateBody(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyCreateSlope(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyCreateHuman(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyCreateReimu(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyCreateMarisa(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applyCreateTsumiBukuro(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applySpawnAllies(World&, const RaycastHit&, const vec3&, uint8);
		static WorldActionResult applySpawnPirates(World&, const RaycastHit&, const vec3&, uint8);
		static void drawCubeEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawSlopeEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawHumanEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawReimuEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawMarisaEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawTsumiBukuroEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawAlliesEffect(World&, const ControllerSystem&, const RaycastHit&);
		static void drawPiratesEffect(World&, const ControllerSystem&, const RaycastHit&);
		static bool handleBuildPartInput(ControllerSystem&, bool, bool, bool, float);
		static void tickDragAction(World&, ControllerSystem&, const RaycastHit&, bool,
			int, float, bool, const vec2&);
		static bool dragActionOwnsCamera(const ControllerSystem&, bool, bool);
		static void tickWorldBodyDrag(World&, ControllerSystem&, const RaycastHit&, bool,
			int, float, bool, const vec2&);
		static void tickHumanDrag(World&, ControllerSystem&, const RaycastHit&, bool,
			int, float, bool);
		static void drawHumanPlacementEffect(World&, const RaycastHit&, HumanSkinId);
		static WorldActionResult spawnEventColumn(World&, const RaycastHit&, FactionId);

	public:
		/** @brief Binds action dispatch to the owning World. */
		explicit WorldActionSystem(World& world) : world(world) {}

		/** @brief Returns an action by its stable catalog index; zero is the inert action. */
		static const WorldActionDefinition& getAction(WorldActionId id);
		/** @brief Returns a category by its zero-based menu index. */
		static const WorldActionCategoryDefinition& getCategory(uint32 index);
		/** @brief Returns the number of categories in the menu. */
		static uint32 getCategoryCount();
		/** @brief Returns the number of actions, excluding the inert zero entry. */
		static uint32 getActionCount();
		/** @brief Counts actions displayed in one category. Category zero means all actions. */
		static uint32 getActionCount(WorldActionCategoryId category_id);
		/** @brief Returns an action ID from one category's menu order. */
		static WorldActionId getActionId(WorldActionCategoryId category_id, uint32 index);

		/** @brief Executes the selected action callback, if it defines one. */
		WorldActionResult apply(WorldActionId id, const RaycastHit& hit,
			const vec3& build_part_size, uint8 build_part_rotation_step) const;
		/** @brief Draws the selected action's world-space preview effect, if defined. */
		void drawEffect(WorldActionId id, const ControllerSystem& controller,
			const RaycastHit& hit) const;
		/** @brief Processes input through the selected action's optional input callback. */
		bool handleInput(WorldActionId id, ControllerSystem& controller,
			bool alt_pressed, bool control_pressed, bool shift_pressed, float scroll_delta) const;
		/** @brief Advances continuous behavior or releases drag captures when no action owns the tick. */
		void tick(WorldActionId id, ControllerSystem& controller, const RaycastHit& hit,
			bool enabled, int mouse_state, float scroll_delta, bool alt_pressed,
			const vec2& cursor_delta) const;
		/** @brief Tests whether the selected action currently owns camera rotation input. */
		bool ownsCameraInput(WorldActionId id, const ControllerSystem& controller,
			bool left_mouse_down, bool alt_pressed) const;
		/** @brief Computes the transform shared by BuildPart placement and its preview. */
		BuildPartPlacement getBuildPartPlacement(const RaycastHit& hit,
			BuildPartShape shape, const vec3& size, uint8 rotation_step) const;
		/** @brief Finds supported positions for the selected five-person event action. */
		uint8 collectEventSpawnPlacements(const RaycastHit& hit, FactionId faction_id,
			EventSpawnPlacement (&placements)[5]) const;
	};
}

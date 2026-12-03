#include <danikk_space_engine/systems/world_action/system.h>

#include <danikk_space_engine/core/runtime.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr WorldActionCategoryId all_category_id = 0;
		constexpr WorldActionCategoryId tools_category_id = 1;
		constexpr WorldActionCategoryId parts_category_id = 2;
		constexpr WorldActionCategoryId human_category_id = 3;
	}

	const WorldActionDefinition* WorldActionSystem::getDefinitions(size_t& count)
	{
		static const WorldActionDefinition definitions[] = {
			{all_category_id, LocalizationTextId::action_none, nullptr},
			{tools_category_id, LocalizationTextId::action_extrude_terrain, applyTerrainExtrude},
			{tools_category_id, LocalizationTextId::action_erase_terrain, applyTerrainErase},
			{tools_category_id, LocalizationTextId::action_drag, nullptr, nullptr, nullptr,
				tickDragAction, dragActionOwnsCamera},
			{parts_category_id, LocalizationTextId::action_cube, applyCreateBody, drawCubeEffect,
				handleBuildPartInput},
			{parts_category_id, LocalizationTextId::action_slope, applyCreateSlope, drawSlopeEffect,
				handleBuildPartInput},
			{human_category_id, LocalizationTextId::action_create_human, applyCreateHuman, drawHumanEffect,
				handleHumanSpawnInput}
		};
		count = sizeof(definitions) / sizeof(definitions[0]);
		return definitions;
	}

	const WorldActionCategoryDefinition* WorldActionSystem::getCategories(size_t& count)
	{
		static const WorldActionCategoryDefinition categories[] = {
			{LocalizationTextId::category_all}, {LocalizationTextId::category_tools},
			{LocalizationTextId::category_parts}, {LocalizationTextId::category_human}};
		count = sizeof(categories) / sizeof(categories[0]);
		return categories;
	}

	const WorldActionDefinition& WorldActionSystem::getAction(WorldActionId id)
	{
		size_t count = 0;
		const WorldActionDefinition* definitions = getDefinitions(count);
		if(id >= count)
		{
			danikk_space_engine::formatFatalError("Invalid world action ID %", id);
		}
		return definitions[id];
	}

	const WorldActionCategoryDefinition& WorldActionSystem::getCategory(uint32 index)
	{
		size_t count = 0;
		const WorldActionCategoryDefinition* categories = getCategories(count);
		if(index >= count)
		{
			danikk_space_engine::formatFatalError("Invalid world action category index %", index);
		}
		return categories[index];
	}

	uint32 WorldActionSystem::getCategoryCount()
	{
		size_t count = 0;
		getCategories(count);
		return static_cast<uint32>(count);
	}

	uint32 WorldActionSystem::getActionCount()
	{
		size_t count = 0;
		getDefinitions(count);
		return static_cast<uint32>(count - 1);
	}

	uint32 WorldActionSystem::getActionCount(WorldActionCategoryId category_id)
	{
		if(category_id == all_category_id)
		{
			return getActionCount();
		}
		size_t count = 0;
		const WorldActionDefinition* definitions = getDefinitions(count);
		uint32 action_count = 0;
		for(uint32 id = 1; id < count; ++id)
		{
			if(definitions[id].category_id == category_id)
			{
				action_count++;
			}
		}
		return action_count;
	}

	WorldActionId WorldActionSystem::getActionId(WorldActionCategoryId category_id, uint32 index)
	{
		size_t count = 0;
		const WorldActionDefinition* definitions = getDefinitions(count);
		if(category_id == all_category_id)
		{
			if(index < getActionCount())
			{
				return index + 1;
			}
			danikk_space_engine::formatFatalError(
				"World action index % is out of range for category %", index, category_id);
		}
		for(uint32 id = 1; id < count; ++id)
		{
			if(definitions[id].category_id != category_id)
			{
				continue;
			}
			if(index == 0)
			{
				return id;
			}
			index--;
		}
		danikk_space_engine::formatFatalError(
			"World action index % is out of range for category %", index, category_id);
		return no_world_action;
	}

	WorldActionResult WorldActionSystem::apply(WorldActionId id, const RaycastHit& hit,
		const vec3& build_part_size, uint8 build_part_rotation_step) const
	{
		const WorldActionDefinition& action = getAction(id);
		if(action.handler != nullptr)
		{
			return action.handler(hit, build_part_size, build_part_rotation_step);
		}
		return WorldActionResult();
	}

	void WorldActionSystem::drawEffect(WorldActionId id, const ControllerSystem& controller,
		const RaycastHit& hit) const
	{
		const WorldActionEffectHandler effect = getAction(id).effect;
		if(effect != nullptr)
		{
			effect(controller, hit);
		}
	}

	bool WorldActionSystem::handleInput(WorldActionId id, ControllerSystem& controller,
		bool alt_pressed, bool control_pressed, bool shift_pressed, float scroll_delta) const
	{
		const WorldActionInputHandler input = getAction(id).input;
		if(input != nullptr)
		{
			return input(controller, alt_pressed, control_pressed, shift_pressed, scroll_delta);
		}
		return false;
	}

	void WorldActionSystem::dispatchContinuousAction(WorldActionId id, ControllerSystem& controller,
		const RaycastHit& hit, bool enabled, bool mouse_down, bool mouse_pressed, bool mouse_released,
		float scroll_delta,
		bool alt_pressed, const vec2& cursor_delta) const
	{
		const WorldActionTickHandler tick_handler = getAction(id).tick;
		if(tick_handler != nullptr)
		{
			tick_handler(controller, hit, enabled, mouse_down, mouse_pressed, mouse_released,
				scroll_delta, alt_pressed, cursor_delta);
		}
		else
		{
			tickDragAction(controller, hit, false, false, false, false,
				0.0f, false, vec2(0.0f));
		}
	}

	bool WorldActionSystem::ownsCameraInput(WorldActionId id, const ControllerSystem& controller,
		bool left_mouse_down, bool alt_pressed) const
	{
		const WorldActionCameraHandler camera = getAction(id).camera;
		return camera != nullptr && camera(controller, left_mouse_down, alt_pressed);
	}

	WorldActionSystem& getWorldActionSystem() { static WorldActionSystem system; return system; }
}

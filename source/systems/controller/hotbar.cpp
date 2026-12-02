#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/world_action/system.h>

#include <danikk_space_engine/core/runtime.h>

namespace danikk_space_engine
{
	/** @copydoc ControllerSystem::selectHotbarSlot */
	void ControllerSystem::selectHotbarSlot(uint32 slot_index)
	{
		if(slot_index >= 36)
			danikk_space_engine::formatFatalError("Hotbar slot index % is out of range", slot_index);
		selected_hotbar_slot = slot_index;
		active_action_id = hotbar_action_ids[slot_index];
	}

	/** @copydoc ControllerSystem::selectWorldAction */
	void ControllerSystem::selectWorldAction(WorldActionId entry_id)
	{
		WorldActionSystem::getAction(entry_id);
		hotbar_action_ids[selected_hotbar_slot] = entry_id;
		active_action_id = entry_id;
	}

	/** @copydoc ControllerSystem::getActiveAction */
	const WorldActionDefinition& ControllerSystem::getActiveAction() const
	{
		return WorldActionSystem::getAction(active_action_id);
	}
}

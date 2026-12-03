#pragma once

#include <danikk_space_engine/systems/unit/internal/state.h>
#include <danikk_space_engine/systems/human/data.h>

namespace danikk_space_engine::unit_system_internal
{
	/** @brief Resolves a registered, living unit and its human component. */
	bool getActiveUnit(UnitAgentState&, HumanData*&);
	/** @brief Assigns units to the selected kind of remembered location. */
	void assignSearchTasks(UnitGroup&, UnitSearchTaskType);
	/** @brief Executes stored orders and migrates units after component traversal. */
	void executeUnitOrders(UnitGroup&);
}

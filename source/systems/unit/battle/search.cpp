#include <danikk_space_engine/systems/unit/internal/battle.h>
#include <danikk_space_engine/systems/unit/internal/orders.h>

namespace danikk_space_engine::unit_system_internal
{
	/** @brief Sends units to investigate lost hostile contacts during battle reconnaissance. */
	void assignBattleSearchOrders(UnitGroup& group)
	{
		assignSearchTasks(group, UnitSearchTaskType::lost_contact);
	}
}

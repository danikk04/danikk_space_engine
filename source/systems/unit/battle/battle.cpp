#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/unit/internal/battle.h>
#include <danikk_space_engine/systems/unit/internal/state.h>

namespace danikk_space_engine::unit_system_internal
{
	/** @brief Runs target selection, contact investigation, and battle reconnaissance. */
	void tickBattle(UnitGroup& group)
	{
		PROFILER_WATCH();
		assignOrders(group);
		assignBattleSearchOrders(group);
		assignBattleReconnaissanceOrders(group);
	}
}

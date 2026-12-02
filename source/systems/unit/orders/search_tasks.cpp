#include <cmath>
#include <danikk_space_engine/systems/world_body/system.h>
#include <limits>

#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/human/damageable.h>

#include <danikk_space_engine/systems/unit/internal/orders.h>
#include <danikk_space_engine/systems/unit/internal/perception.h>
#include <danikk_space_engine/systems/unit/internal/state.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/faction/faction.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/human/system.h>

namespace danikk_space_engine::unit_system_internal
{
	/** @brief Resolves a body's current world-space position for a stored local search point. */
	glm::dvec3 getSearchWorldPosition(const World& world, const UnitSearchLocation& location)
	{
		if(!world.getWorldBodySystem().isWorldBodyActive(location.body_id)) return glm::dvec3(std::numeric_limits<double>::max());
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(location.body_id);
		return body.position + body.rotation * location.body_local_position;
	}

	/** @brief Checks nearby indexed humans and defers destruction of visible eligible corpses. */
	void inspectNearbyCorpses(World& world, const UnitGroup& system,
		const glm::dvec3& search_position, const glm::dvec3& eye_position,
		double search_radius_squared, WorldBodyId body_id, DynamicArray<HumanId>& pending_destruction)
	{
		if(!world.getWorldBodySystem().isWorldBodyActive(body_id)) return;
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(body_id);
		const glm::dvec3 local_search_position = glm::conjugate(body.rotation)
			* (search_position - body.position);
		DynamicArray<HumanId> nearby_humans;
		world.getUnitSystem().collectNearbyHumanIds(body_id, local_search_position,
			std::sqrt(search_radius_squared), nearby_humans);
		for(HumanId id : nearby_humans)
		{
			const HumanData* corpse_data = world.getHumanSystem().findHuman(id);
			if(corpse_data == nullptr) continue;
			const HumanState& corpse = *corpse_data;
			if(!corpse.hasDeathTimestamp()) continue;
			if(corpse.faction_id >= world.getFactionSystem().size()
				|| system.faction_id >= world.getFactionSystem().size()) continue;
			const bool is_ally = corpse.faction_id == system.faction_id;
			const bool is_hostile = world.getFactionSystem().getRelation(
				system.faction_id, corpse.faction_id).type == FactionRelationType::hostile;
			if(!is_ally && !is_hostile) continue;
			const glm::dvec3 corpse_position = world.getHumanSystem().getWorldPosition(*corpse_data);
			const glm::dvec3 search_offset = corpse_position - search_position;
			if(glm::dot(search_offset, search_offset) > search_radius_squared) continue;
			if(corpse_data->damageable.getHealth() > 0.0f) continue;
			const glm::dvec3 ray = corpse_position - eye_position;
			const double ray_length = glm::length(ray);
			if(ray_length > 0.001)
			{
				const RaycastHit hit = world.getRaycastSystem().cast(eye_position, vec3(ray), static_cast<float>(ray_length));
				if(hit.hit && hit.distance < ray_length - 0.1) continue;
			}
			pending_destruction.push(corpse_data->id);
		}
	}

	/** @brief Deletes visible allied or hostile corpses close to an inspected search location. */
	void removeCorpsesAtSearchLocation(World& world, const UnitGroup& system,
		const HumanData& inspector, const HumanState& inspector_component,
		const UnitSearchLocation& location, const glm::dvec3& search_position,
		DynamicArray<HumanId>& pending_destruction)
	{
		PROFILER_WATCH();
		const glm::dvec3 eye_position = world.getHumanSystem().getWorldPosition(inspector)
			+ glm::dvec3(inspector_component.up * (inspector_component.getHeight() * 0.25f));
		constexpr double search_radius = 2.5;
		constexpr double search_radius_squared = search_radius * search_radius;
		inspectNearbyCorpses(world, system, search_position, eye_position,
			search_radius_squared, location.body_id, pending_destruction);
	}

	/** @brief Assigns agents to the selected category of persistent search locations. */
	void assignSearchTasks(World& world, UnitGroup& system, UnitSearchTaskType task_type)
	{
		PROFILER_WATCH();
		const bool corpse_recovery = task_type == UnitSearchTaskType::corpse_recovery;
		if(!system.has_had_enemy_contact) return;
		if(corpse_recovery ? system.war_active : (!system.war_active || system.enemy_seen_this_tick)) return;

		if(!corpse_recovery)
			for(UnitAgentState& agent : system.agents)
			{
				agent.order.clear();
				agent.substate = UnitSubstate::reconnaissance;
			}
		if(system.search_locations.size() == 0) return;

		DynamicArray<UnitSearchCandidate>& candidates = system.search_candidates;
		DynamicArray<HumanId> pending_human_destruction;
		candidates.clear();
		candidates.reserve(system.agents.size());
		for(UnitAgentState& agent : system.agents)
		{
			HumanData* human = nullptr;
			if(!getActiveUnit(world, agent, human) || human->faction_id != system.faction_id) continue;
			const WorldBodyId body_id = human->world_body_id;
			const glm::dvec3 position = world.getHumanSystem().getWorldPosition(*human);
			candidates.push(UnitSearchCandidate{agent.human_id, human, &agent, human, body_id, position, false});
		}

		// Reserve agents already assigned to valid locations before assigning the remaining units.
		for(const UnitSearchLocation& location : system.search_locations)
		{
			if(location.is_corpse != corpse_recovery) continue;
			if(location.assigned_human_id == static_cast<HumanId>(-1)) continue;
			for(UnitSearchCandidate& candidate : candidates)
			{
				if(candidate.human_id != location.assigned_human_id
					|| candidate.body_id != location.body_id) continue;
				candidate.assigned_to_search = true;
				break;
			}
		}

		auto eraseCurrentLocation = [&system](size_t index)
		{
			for(size_t shift = index + 1; shift < system.search_locations.size(); ++shift)
				system.search_locations[shift - 1] = static_cast<UnitSearchLocation&&>(system.search_locations[shift]);
			system.search_locations.resize(system.search_locations.size() - 1);
		};

		for(size_t index = 0; index < system.search_locations.size();)
		{
			UnitSearchLocation& location = system.search_locations[index];
			if(location.is_corpse != corpse_recovery) { ++index; continue; }
			UnitSearchCandidate* assigned_unit = nullptr;
			if(location.assigned_human_id != static_cast<HumanId>(-1))
			{
				for(UnitSearchCandidate& candidate : candidates)
					if(candidate.human_id == location.assigned_human_id)
					{
						assigned_unit = &candidate;
						break;
					}
				if(assigned_unit == nullptr || assigned_unit->body_id != location.body_id)
				{
					if(assigned_unit != nullptr) assigned_unit->assigned_to_search = false;
					location.assigned_human_id = static_cast<HumanId>(-1);
				}
				else if(world.getWorldBodySystem().isWorldBodyActive(location.body_id))
				{
					if(corpse_recovery) assigned_unit->agent->global_state = UnitGlobalState::work;
					const glm::dvec3 target_position = getSearchWorldPosition(world, location);
					const glm::dvec3 offset = target_position - assigned_unit->position;
					const bool reached_location = glm::dot(offset, offset) <= 1.5 * 1.5;
					assigned_unit->agent->substate = corpse_recovery
						? (reached_location ? UnitSubstate::collecting_corpses : UnitSubstate::moving_to_work)
						: UnitSubstate::reconnaissance;
					if(reached_location)
					{
						if(corpse_recovery)
						removeCorpsesAtSearchLocation(world, system, *assigned_unit->data,
								*assigned_unit->human, location, target_position, pending_human_destruction);
						assigned_unit->assigned_to_search = false;
						eraseCurrentLocation(index);
						continue;
					}
					assigned_unit->agent->order.has_move_target = true;
					assigned_unit->agent->order.move_target_world = target_position;
					assigned_unit->agent->order.has_look_target = true;
					assigned_unit->agent->order.look_target_world = target_position;
					++index;
					continue;
				}
			}

			if(location.assigned_human_id == static_cast<HumanId>(-1))
			{
				const glm::dvec3 target_position = getSearchWorldPosition(world, location);
				UnitSearchCandidate* nearest_candidate = nullptr;
				double nearest_distance_squared = std::numeric_limits<double>::max();
				for(UnitSearchCandidate& candidate : candidates)
				{
					if(candidate.body_id != location.body_id || candidate.agent->order.has_attack_target
						|| candidate.assigned_to_search) continue;
					const glm::dvec3 offset = candidate.position - target_position;
					const double distance_squared = glm::dot(offset, offset);
					if(distance_squared < nearest_distance_squared)
					{
						nearest_distance_squared = distance_squared;
						nearest_candidate = &candidate;
					}
				}
				if(nearest_candidate == nullptr) { ++index; continue; }
				location.assigned_human_id = nearest_candidate->human_id;
				nearest_candidate->assigned_to_search = true;
				if(corpse_recovery) nearest_candidate->agent->global_state = UnitGlobalState::work;
				const glm::dvec3 offset = target_position - nearest_candidate->position;
				const bool reached_location = glm::dot(offset, offset) <= 1.5 * 1.5;
				nearest_candidate->agent->substate = corpse_recovery
					? (reached_location ? UnitSubstate::collecting_corpses : UnitSubstate::moving_to_work)
					: UnitSubstate::reconnaissance;
				if(reached_location)
				{
					if(corpse_recovery)
						removeCorpsesAtSearchLocation(world, system, *nearest_candidate->data,
							*nearest_candidate->human, location, target_position, pending_human_destruction);
					nearest_candidate->assigned_to_search = false;
					eraseCurrentLocation(index);
					continue;
				}
				nearest_candidate->agent->order.has_move_target = true;
				nearest_candidate->agent->order.move_target_world = target_position;
				nearest_candidate->agent->order.has_look_target = true;
				nearest_candidate->agent->order.look_target_world = target_position;
			}
			++index;
		}
		candidates.clear();
		for(HumanId id : pending_human_destruction) world.getHumanSystem().destroyHuman(id);
	}
}

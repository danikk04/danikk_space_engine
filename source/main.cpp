#include <cstdlib>
#include <danikk_space_engine/systems/world_body/system.h>
#include <cmath>
#include <cstdio>
#include <limits>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/gui/gui.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/assets/human_skin.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/human/damageable.h>
#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/material.h>
#include <danikk_engine/danikk_engine.h>
#include <danikk_engine/dynamic_mesh.h>
#include <danikk_engine/input.h>
#include <danikk_engine/render_statistics.h>
#include <danikk_framework/memory.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/systems/human/system.h>

namespace danikk_engine_game
{
	using namespace danikk_space_engine;

	namespace
	{
		World world;

		void profileEngineFrame(danikk_engine::FrameProfileEvent event, const char* name, uint64 elapsed_nanoseconds)
		{
			TelemetrySystem& telemetry = world.getTelemetrySystem();
			switch(event)
			{
				case danikk_engine::FrameProfileEvent::begin_frame:
					telemetry.beginTick();
					return;
				case danikk_engine::FrameProfileEvent::measured_scope:
					telemetry.profiling_system.recordScope(name, elapsed_nanoseconds);
					return;
				case danikk_engine::FrameProfileEvent::end_frame:
					telemetry.endTick();
					return;
			}
		}

		/** @brief Appends a fixed two-decimal value using a dot regardless of the active locale. */
		void appendGuiNumber(String& text, double value)
		{
			char buffer[64];
			const int length = std::snprintf(buffer, sizeof(buffer), "%.2f", value);
			if(length <= 0) return;
			for(int index = 0; index < length; ++index)
				if(buffer[index] == ',') buffer[index] = '.';
			text.append(buffer, static_cast<size_t>(length));
		}

		/** @brief Appends three coordinates with slash separators and fixed dot-decimal formatting. */
		void appendGuiPosition(String& text, const glm::dvec3& position)
		{
			appendGuiNumber(text, position.x);
			text << '/';
			appendGuiNumber(text, position.y);
			text << '/';
			appendGuiNumber(text, position.z);
		}

		/** @brief Appends a localized label when its catalog entry is available. */
		void appendLocalizedText(String& text, LocalizationTextId text_id)
		{
			const char* value = getLocalizationSystem().getText(text_id);
			if(value != nullptr)
			{
				text.append(value);
			}
		}

		struct SelectedUnitsSummary
		{
			uint32 count = 0;
			double total_health_percent = 0.0;
			uint32 health_samples = 0;
		};

		/** @brief Samples the selected living allied units for the summary panel. */
		SelectedUnitsSummary getSelectedUnitsSummary(const World& world)
		{
			SelectedUnitsSummary summary;
			for(const SelectedUnitRef& reference : world.getControllerSystem().selected_unit_refs)
			{
				const HumanData* human_data = world.getHumanSystem().findHuman(reference.human_id);
				if(human_data == nullptr || human_data->generation_id != reference.generation_id
					|| !world.getWorldBodySystem().isWorldBodyActive(human_data->world_body_id)) continue;
				const HumanState& human = *human_data;
				if(human.faction_id != base_faction_ids::player || human.hasDeathTimestamp()) continue;
				++summary.count;
				const DamageableComponent& damageable = human_data->damageable;
				const float maximum_health = getDamageableDefinition(damageable.definition_id).max_health;
				if(maximum_health <= 0.0f) continue;
				summary.total_health_percent += glm::clamp(
					damageable.getHealth() / maximum_health, 0.0f, 1.0f) * 100.0;
				++summary.health_samples;
			}
			return summary;
		}

		/** @brief Resolves the selected spawn skin to its localized display name. */
		LocalizationTextId getHumanSkinTextId(HumanSkinId skin_id)
		{
			switch(skin_id)
			{
				case human_skin_ids::usmc_marpat_woodland:
					return LocalizationTextId::human_skin_usmc_marpat_woodland;
				case human_skin_ids::reimu_hakurei:
					return LocalizationTextId::human_skin_reimu_hakurei;
				case human_skin_ids::marisa_kirisame:
					return LocalizationTextId::human_skin_marisa_kirisame;
				case human_skin_ids::tsumi_bukuro:
					return LocalizationTextId::human_skin_tsumi_bukuro;
			}
			return LocalizationTextId::human_skin_usmc_marpat_woodland;
		}

		/** @brief Writes the values shown in the debug overlay directly from their owning systems. */
		void writeWorldDebugInfo(const void* source, String& text)
		{
			appendLocalizedText(text, LocalizationTextId::debug_mesh_count_label);
			text << ' ';
			formatAppend(text, "%\n", danikk_engine::getActiveMeshCount());
			appendLocalizedText(text, LocalizationTextId::debug_draw_calls_label);
			text << ' ';
			formatAppend(text, "%\n", danikk_engine::getLastFrameDrawCallCount());
			if(source == nullptr)
			{
				appendLocalizedText(text, LocalizationTextId::debug_world_unavailable);
				text << '\n';
				return;
			}
			const World& world = *static_cast<const World*>(source);
			const glm::dvec3 camera_position = world.getCameraSystem().getWorldPosition();
			const ControllerSystem& controller = world.getControllerSystem();
			appendLocalizedText(text, LocalizationTextId::debug_mode_label);
			text << ' ';
			appendLocalizedText(text, controller.mode == PlayerMode::commander
				? LocalizationTextId::mode_commander : LocalizationTextId::mode_god);
			text << '\n';
			float average_mesh_generation_time_ms = 0.0f;
			appendLocalizedText(text, LocalizationTextId::debug_mesh_generation_average_label);
			text << ' ';
			if(world.getMeshGenerationSystem().getAverageGenerationTimeMilliseconds(
				average_mesh_generation_time_ms))
			{
				appendGuiNumber(text, average_mesh_generation_time_ms);
				text << ' ';
				appendLocalizedText(text, LocalizationTextId::unit_milliseconds);
				text << '\n';
			}
			else
			{
				appendLocalizedText(text, LocalizationTextId::debug_collecting);
				text << '\n';
			}

			const WorldActionDefinition& active_action = controller.getActiveAction();
			if(active_action.category_id == 2 && active_action.input != nullptr)
			{
				const char* size_axis_name = controller.build_part_size_axis == 0 ? "X"
					: controller.build_part_size_axis == 1 ? "Y" : "Z";
				appendLocalizedText(text, LocalizationTextId::debug_build_size_label);
				text << ' ';
				appendGuiNumber(text, controller.build_part_size.x);
				text << " x ";
				appendGuiNumber(text, controller.build_part_size.y);
				text << " x ";
				appendGuiNumber(text, controller.build_part_size.z);
				text << ' ';
				appendLocalizedText(text, LocalizationTextId::unit_meters);
				text << '\n';
				appendLocalizedText(text, LocalizationTextId::debug_build_rotation_label);
				text << ' ';
				formatAppend(text, "% ", static_cast<uint32>(controller.build_part_rotation_step) * 90);
				appendLocalizedText(text, LocalizationTextId::unit_degrees);
				text << ' ';
				appendLocalizedText(text, LocalizationTextId::debug_wheel_hint);
				text << '\n';
				appendLocalizedText(text, LocalizationTextId::debug_size_axis_label);
				text << ' ' << size_axis_name << ' ';
				appendLocalizedText(text, LocalizationTextId::debug_size_axis_hint);
				text << '\n';
			}
			else if(active_action.category_id == 3)
			{
				appendLocalizedText(text, LocalizationTextId::debug_human_group_label);
				text << ' ';
				formatAppend(text, "% x %\n", controller.human_spawn_columns, controller.human_spawn_rows);
				appendLocalizedText(text, LocalizationTextId::debug_human_type_label);
				text << ' ';
				appendLocalizedText(text, getHumanSkinTextId(controller.selected_human_skin_id));
				text << '\n';
			}

			appendLocalizedText(text, LocalizationTextId::debug_camera_speed_label);
			text << ' ';
			appendGuiNumber(text, controller.camera_movement_speed);
			text << ' ';
			appendLocalizedText(text, LocalizationTextId::unit_meters_per_second);
			text << '\n';
			double nearest_surface_distance = std::numeric_limits<double>::max();
			double nearest_planet_height = 0.0;
			const PlanetData* nearest_planet = nullptr;
			for(const PlanetData& planet : world.getPlanetSystem().getPlanets())
			{
				const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
				const glm::dvec3 planet_local_camera_position = glm::conjugate(body.rotation)
					* (camera_position - body.position);
				const double height = world.getPlanetSystem().getPlanetHeightAboveSurface(
					planet.id, planet_local_camera_position);
				const double distance = std::abs(height);
				if(distance >= nearest_surface_distance)
				{
					continue;
				}
				nearest_surface_distance = distance;
				nearest_planet_height = height;
				nearest_planet = &planet;
			}
			appendLocalizedText(text, LocalizationTextId::debug_planet_height_label);
			text << ' ';
			if(nearest_planet != nullptr)
			{
				appendGuiNumber(text, nearest_planet_height);
			}
			else
			{
				appendLocalizedText(text, LocalizationTextId::debug_unavailable);
			}
			text << ' ';
			appendLocalizedText(text, LocalizationTextId::unit_meters);
			text << '\n';
			appendLocalizedText(text, LocalizationTextId::debug_target_terrain_depth_label);
			text << ' ';
			uint8 target_depth = 0;
			if(nearest_planet != nullptr && world.getMeshOctreePlanetRenderSystem().getTargetTerrainDepth(nearest_planet->id, target_depth))
			{
				formatAppend(text, "%", static_cast<uint32>(target_depth));
			}
			else
			{
				appendLocalizedText(text, LocalizationTextId::debug_unavailable);
			}
			text << '\n';
			const glm::dvec3 truncated_camera_position = glm::trunc(camera_position * 100.0) / 100.0;
			appendLocalizedText(text, LocalizationTextId::debug_camera_position_label);
			text << ' ';
			appendGuiPosition(text, truncated_camera_position);
		}

		/** @brief Formats the selected allied-unit count and average health. */
		void writeSelectedUnits(const void* source, String& text)
		{
			if(source == nullptr) return;
			const SelectedUnitsSummary summary = getSelectedUnitsSummary(
				*static_cast<const World*>(source));
			if(summary.count == 0) return;
			appendLocalizedText(text, LocalizationTextId::selected_units_label);
			text << ' ';
			formatAppend(text, "%\n", summary.count);
			appendLocalizedText(text, LocalizationTextId::selected_average_health_label);
			text << ' ';
			if(summary.health_samples == 0)
			{
				appendLocalizedText(text, LocalizationTextId::selected_health_unavailable);
				return;
			}
			formatAppend(text, "%", static_cast<uint64>(
				summary.total_health_percent / summary.health_samples + 0.5));
			text << '%';
		}

		/** @brief Reports whether any selected living allied unit should show the panel. */
		bool hasSelectedUnits(const void* source)
		{
			return source != nullptr
				&& getSelectedUnitsSummary(*static_cast<const World*>(source)).count > 0;
		}

		/** @brief Reads camera orientation and projection settings for catalog previews. */
		void readPreviewCamera(const void* source, vec3& front, vec3& up, float& vertical_fov_degrees)
		{
			if(source == nullptr) return;
			const CameraSystem& camera = *static_cast<const CameraSystem*>(source);
			front = camera.getFront();
			up = camera.getUp();
			vertical_fov_degrees = camera.vertical_fov_degrees;
		}
	}

	/** @brief Applies actions emitted by GUI widgets to the owning World's controller. */
	void applyGUIActions(World& world, GUI& gui)
	{
		for(const GUIAction& action : gui.getPendingActions())
		{
			switch(action.type)
			{
				case GUIActionType::toggle_world_action_catalog:
					world.getControllerSystem().world_action_catalog_open = !world.getControllerSystem().world_action_catalog_open;
					break;
				case GUIActionType::close_world_action_catalog:
					world.getControllerSystem().world_action_catalog_open = false;
					break;
				case GUIActionType::select_world_action:
					world.getControllerSystem().selectWorldAction(action.world_action_id);
					world.getControllerSystem().world_action_catalog_open = false;
					break;
				case GUIActionType::select_hotbar_slot:
					world.getControllerSystem().selectHotbarSlot(action.hotbar_slot);
					break;
			}
		}
		gui.clearPendingActions();
	}

    /** @brief Keeps the engine lifecycle callback after removing the optional NPC diagnostics scenario. */
    void pre_begin()
    {
    }

	/**
	 * @brief Saves configuration and shuts down world-owned resources.
	 *
	 * Configuration is persisted before World::shutdown() stops and joins the mesh worker, rejects
	 * outstanding generation results, and releases meshes while the graphics context is still alive.
	 */
	void end()
	{
		danikk_engine::setFrameProfileCallback(nullptr);
		config.save();
		world.shutdown();
	}

    /**
	 * @brief Attempts to load settings, initializes shared assets and UI, then creates the world.
	 * @details Graphics context creation is managed by the framework before this callback. The
	 * callback sets the window title, attempts to load `settings.cfg`, loads shared assets,
	 * item/human catalogs and human skins, then loads built-in materials. It next defines and composes the debug
	 * label, initializes World and its base scenario, and finally
	 * selects the base 2D shader for GUI rendering. A missing settings file leaves the defaults in
	 * use. The return value of `config.load()` is not checked here, so startup continues after a
	 * configuration read or parse error.
     */
    void begin()
    {
		getLocalizationSystem().init();
		setWindowTitle(getLocalizationSystem().getText(LocalizationTextId::window_title));
		config.load();
		launchCheckRSSDiff(static_asset_collection.load());
		loadHumanSkins();
		loadMaterials();
		gui.define();
		gui.compose();
		gui.addMessage(getLocalizationSystem().getText(LocalizationTextId::notice_hello_world));
		world.init();
		gui.bindDebugInfo(&world, writeWorldDebugInfo);
		gui.bindSelectedUnits(&world, writeSelectedUnits, &world, hasSelectedUnits);
		gui.bindHotbar(world.getControllerSystem().hotbar_action_ids,
			&world.getControllerSystem().selected_hotbar_slot, &world.getControllerSystem().world_action_catalog_open);
		gui.bindPreviewCamera(&world.getCameraSystem(), readPreviewCamera);
    	static_asset_collection.base2d_shader.use();
		danikk_engine::setFrameProfileCallback(profileEngineFrame);
    }

    /**
     * @brief Executes one application frame in GUI, input, simulation, and rendering order.
     */
    void frame()
    {
		DSE_WATCH();
		gui.tick();
		applyGUIActions(world, gui);
		if(getKeyboardState(keyboard_buttons::escape) == button_states::press)
		{
			exit();
		}
		world.tick();
		world.render();
    }
}

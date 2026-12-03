#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/fwd.h>
#include <danikk_space_engine/geometry/build_part.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_framework/glm.h>

namespace danikk_space_engine
{
	inline constexpr WorldActionId no_world_action = 0;

	/** @brief Result returned by a world action; reserved for future selection changes. */
	struct WorldActionResult
	{
	};

	using WorldActionHandler = WorldActionResult(*)(World&, const RaycastHit&, const vec3&, uint8);
	using WorldActionEffectHandler = void(*)(World&, const ControllerSystem&, const RaycastHit&);
	using WorldActionInputHandler = bool(*)(ControllerSystem&, bool, bool, bool, float);
	using WorldActionTickHandler = void(*)(World&, ControllerSystem&, const RaycastHit&, bool,
		bool, bool, bool, float, bool, const vec2&);
	using WorldActionCameraHandler = bool(*)(const ControllerSystem&, bool, bool);

	/** @brief Display metadata for one category in the world-action menu. */
	struct WorldActionCategoryDefinition
	{
		/** @brief Localization key for the category label displayed in the menu. */
		LocalizationTextId text_id = LocalizationTextId::category_all;
	};

	/** @brief Callback and display metadata for one selectable world action. */
	struct WorldActionDefinition
	{
		/** @brief Menu category containing this action. */
		WorldActionCategoryId category_id = 0;
		/** @brief Localization key for the action label shown in the menu and hotbar. */
		LocalizationTextId text_id = LocalizationTextId::action_none;
		/** @brief Action callback; null marks the inert action at index zero. */
		WorldActionHandler handler = nullptr;
		/** @brief Optional world-space effect displayed while this action is selected. */
		WorldActionEffectHandler effect = nullptr;
		/** @brief Optional callback for action-specific input processing. */
		WorldActionInputHandler input = nullptr;
		/** @brief Optional callback for continuous action behavior. */
		WorldActionTickHandler tick = nullptr;
		/** @brief Optional callback indicating ownership of camera input. */
		WorldActionCameraHandler camera = nullptr;
	};

	/** @brief Body-local placement data shared by BuildPart execution and its world preview. */
	struct BuildPartPlacement
	{
		/** @brief World-space center of the proposed BuildPart. */
		glm::dvec3 world_position = glm::dvec3(0.0);
		/** @brief Body-local orientation stored on the BuildPart. */
		mat4 body_local_rotation = mat4(1.0f);
		/** @brief World-space orientation used to render the placement preview. */
		mat4 world_rotation = mat4(1.0f);
		/** @brief Existing body to attach to, or invalid when placement creates a new body. */
		WorldBodyId body_id = static_cast<WorldBodyId>(-1);
		/** @brief BuildObject receiving the new part, or invalid when placement creates one. */
		BuildObjectId build_object_id = static_cast<BuildObjectId>(-1);
		/** @brief Hit BuildPart used as the local grid reference; not a structural parent. */
		BuildPartId reference_build_part_id = static_cast<BuildPartId>(-1);
	};
}

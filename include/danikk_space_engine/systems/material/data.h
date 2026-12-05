#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/texture_2d.h>

namespace danikk_space_engine
{
	/** @brief Built-in material IDs; each value is the corresponding material-system index. */
	namespace default_materials
	{
		inline constexpr MaterialId void_material = 0;
		inline constexpr MaterialId grass = 1;
		inline constexpr MaterialId stone = 2;
		inline constexpr MaterialId lava = 3;
		inline constexpr MaterialId water = 4;
		inline constexpr MaterialId magma = 5;
		inline constexpr MaterialId build_part = 6;
		inline constexpr MaterialId dirt = 7;
		inline constexpr MaterialId sand = 8;
		inline constexpr MaterialId count = sand + 1;
	}

	/** @brief Material metadata, display tint, and its sampled Vulkan texture. */
	struct MaterialData
	{
		const char* system_name = nullptr; 	/** Stable lowercase key used by simulation and saves. */
		glm::vec3 color = glm::vec3(1.0f); 	/** RGB tint multiplied with the material texture. */
		render::Texture2D texture; 		/** Repeating albedo texture; white for materials without an image. */

		MaterialData() = default;
		MaterialData(const char* system_name, uint32 hexrgb_color);
	};
}

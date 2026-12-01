#pragma once

#include <danikk_space_engine/id.h>
#include <danikk_engine/texture.h>

namespace danikk_space_engine
{
	/** @brief Selects the arm geometry layout used by a Minecraft skin atlas. */
	enum class HumanSkinModelType : uint8
	{
		classic, ///< Four-pixel-wide arms.
		slim ///< Three-pixel-wide arms.
	};

	namespace human_skin_ids
	{
		/** @brief ID of the empty fallback skin. */
		inline constexpr HumanSkinId none = 0;
		/** @brief ID of the bundled USMC MARPAT Woodland soldier skin. */
		inline constexpr HumanSkinId usmc_marpat_woodland = 1;
		/** @brief ID of the bundled Reimu Hakurei skin. */
		inline constexpr HumanSkinId reimu_hakurei = 2;
		/** @brief ID of the bundled Marisa Kirisame skin. */
		inline constexpr HumanSkinId marisa_kirisame = 3;
		/** @brief ID of the bundled Tsumi-bukuro skin. */
		inline constexpr HumanSkinId tsumi_bukuro = 4;
	}

	/** @brief Owns the name and a separately allocated texture wrapper for one skin. */
	struct HumanSkin
	{
		/** @brief Display/debug name of the skin. */
		const char* name = "";
		/** @brief Skin atlas texture; null for the fallback skin. */
		danikk_engine::Texture* texture = nullptr;
		/** @brief Classic or slim arm geometry expected by this skin's UV layout. */
		HumanSkinModelType model_type = HumanSkinModelType::classic;

		/** @brief Creates an empty fallback skin record. */
		HumanSkin() = default;
		HumanSkin(const HumanSkin&) = delete;
		HumanSkin(HumanSkin&& other) noexcept;
		HumanSkin& operator=(const HumanSkin&) = delete;
		HumanSkin& operator=(HumanSkin&& other) noexcept;
		~HumanSkin();
		/** @brief Loads one skin atlas and records its arm model type. */
		HumanSkin(const char* name, const char* texture_name,
			HumanSkinModelType model_type = HumanSkinModelType::classic);
	};

	/** @brief Clears and loads the built-in human skin catalog, reserving ID zero for fallback. */
	void loadHumanSkins();
	/** @brief Returns the skin record at an index-based ID or fails for an invalid ID. */
	HumanSkin& getHumanSkin(HumanSkinId skin_id);
}

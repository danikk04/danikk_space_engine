#pragma once

#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/texture.h>
#include <danikk_framework/dynamic_array.h>

namespace danikk_space_engine
{
	/** @brief Selects the arm geometry layout used by a Minecraft skin atlas. */
	enum class MinecraftSkinModelType : uint8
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
	struct MinecraftSkin
	{
		/** @brief Display/debug name of the skin. */
		const char* name = "";
		/** @brief Skin atlas texture; null for the fallback skin. */
		Texture* texture = nullptr;
		/** @brief Classic or slim arm geometry expected by this skin's UV layout. */
		MinecraftSkinModelType model_type = MinecraftSkinModelType::classic;

		/** @brief Creates an empty fallback skin record. */
		MinecraftSkin() = default;
		MinecraftSkin(const MinecraftSkin&) = delete;
		MinecraftSkin(MinecraftSkin&& other) noexcept;
		MinecraftSkin& operator=(const MinecraftSkin&) = delete;
		MinecraftSkin& operator=(MinecraftSkin&& other) noexcept;
		~MinecraftSkin();
		/** @brief Loads one skin atlas and records its arm model type. */
		MinecraftSkin(const char* name, const char* texture_name,
			MinecraftSkinModelType model_type = MinecraftSkinModelType::classic);
	};

	/** @brief Owns Minecraft skin data and loads the built-in catalog with ID zero reserved for fallback. */
	class MinecraftSkinCollection
	{
	public:
		void load();
		MinecraftSkin& getSkin(HumanSkinId skin_id);

	private:
		DynamicArray<MinecraftSkin> skins;
	};

	/** @brief Returns the process-wide Minecraft skin collection. */
	MinecraftSkinCollection& getMinecraftSkinCollection();
}

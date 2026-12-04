#pragma once

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	/** @brief Stable handle for a living or dead human owned by HumanSystem. */
	using HumanId = uint32;
	/** @brief 32-bit handle for a world-space body and its transform. */
	using WorldBodyId = uint32;
	/** @brief 32-bit handle for construction metadata associated with a WorldBody. */
	using BuildObjectId = uint32;
	/** @brief 32-bit handle for a structural part owned by a BuildObject. */
	using BuildPartId = uint32;
	/** @brief Stable handle for a planet owned by PlanetSystem. */
	using PlanetId = uint32;
	/** @brief 32-bit index identifying a material definition. */
	using MaterialId = uint32;
	/** @brief 32-bit index identifying a planet settings preset. */
	using PlanetSettingsId = uint32;
	/** @brief 32-bit handle for a terrain-edit record in a planet's sparse edit storage. */
	using PlanetTerrainEditId = uint32;
	/** @brief Stable index of one spatial node in a planet terrain octree. */
	/** @brief 32-bit index identifying a human visual appearance. */
	using HumanSkinId = uint32;
	namespace human_skin_ids
	{
		/** @brief ID of the empty fallback appearance. */
		inline constexpr HumanSkinId none = 0;
		/** @brief ID of the bundled USMC MARPAT Woodland appearance. */
		inline constexpr HumanSkinId usmc_marpat_woodland = 1;
		/** @brief ID of the bundled Reimu Hakurei appearance. */
		inline constexpr HumanSkinId reimu_hakurei = 2;
		/** @brief ID of the bundled Marisa Kirisame appearance. */
		inline constexpr HumanSkinId marisa_kirisame = 3;
		/** @brief ID of the bundled Tsumi-bukuro appearance. */
		inline constexpr HumanSkinId tsumi_bukuro = 4;
	}
	/** @brief 32-bit index into the item-category definition table. */
	using ItemCategoryId = uint32;
	/** @brief 32-bit index into the concrete item-definition catalog. */
	using ItemDefinitionId = uint32;
	/** @brief Index of a projectile definition. */
	using ProjectileDefinitionId = uint32;
	/** @brief Index of a selectable world-action catalog entry. */
	using WorldActionId = uint32;
	/** @brief 32-bit index identifying a category in the world-action catalog. */
	using WorldActionCategoryId = uint32;
	/** @brief Index of a faction in the current world. */
	using FactionId = uint32;
	/** @brief Index of a built-in faction template. */
	using FactionDefinitionId = uint32;
	/** @brief Index into the damageable-object definition table. */
	using DamageableDefinitionId = uint32;

}

#include <danikk_space_engine/assets/minecraft_skin.h>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	MinecraftSkin::MinecraftSkin(const char* name, const char* texture_name, MinecraftSkinModelType model_type)
		: name(name), texture(new Texture(texture_name)), model_type(model_type)
	{}

	MinecraftSkin::MinecraftSkin(MinecraftSkin&& other) noexcept
		: name(other.name), texture(other.texture), model_type(other.model_type)
	{
		other.texture = nullptr;
	}

	MinecraftSkin& MinecraftSkin::operator=(MinecraftSkin&& other) noexcept
	{
		if(this == &other) return *this;
		delete texture;
		name = other.name;
		texture = other.texture;
		model_type = other.model_type;
		other.texture = nullptr;
		return *this;
	}

	MinecraftSkin::~MinecraftSkin()
	{
		delete texture;
	}

	MinecraftSkinCollection& getMinecraftSkinCollection()
	{
		static MinecraftSkinCollection collection;
		return collection;
	}

	void MinecraftSkinCollection::load()
	{
		skins.clear();
		skins.pushCtor();
		skins.pushCtor("USMC MARPAT Woodland",
			"minecraft_skins/medium-loadout-marpat-woodland-14906056-e1810");
		skins.pushCtor("Reimu Hakurei", "minecraft_skins/touhou_reimu", MinecraftSkinModelType::slim);
		skins.pushCtor("Marisa Kirisame", "minecraft_skins/touhou_marisa", MinecraftSkinModelType::slim);
		skins.pushCtor("Tsumi-bukuro", "minecraft_skins/touhou_tsumi_bukuro");
	}

	MinecraftSkin& MinecraftSkinCollection::getSkin(HumanSkinId skin_id)
	{
		if(skin_id >= skins.size()) formatFatalError("Invalid Minecraft skin ID %", skin_id);
		return skins[skin_id];
	}
}

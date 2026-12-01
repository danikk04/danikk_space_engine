#include <danikk_space_engine/assets/human_skin.h>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	namespace
	{
		DynamicArray<HumanSkin> human_skins;
	}

	HumanSkin::HumanSkin(const char* name, const char* texture_name, HumanSkinModelType model_type)
		: name(name), texture(new Texture(texture_name, texture_filters::nearest)), model_type(model_type)
	{}

	HumanSkin::HumanSkin(HumanSkin&& other) noexcept
		: name(other.name), texture(other.texture), model_type(other.model_type)
	{
		other.texture = nullptr;
	}

	HumanSkin& HumanSkin::operator=(HumanSkin&& other) noexcept
	{
		if(this == &other) return *this;
		delete texture;
		name = other.name;
		texture = other.texture;
		model_type = other.model_type;
		other.texture = nullptr;
		return *this;
	}

	HumanSkin::~HumanSkin()
	{
		delete texture;
	}

	void loadHumanSkins()
	{
		human_skins.clear();
		human_skins.pushCtor();
		human_skins.pushCtor("USMC MARPAT Woodland",
			"minecraft_skins/medium-loadout-marpat-woodland-14906056-e1810");
		human_skins.pushCtor("Reimu Hakurei", "minecraft_skins/touhou_reimu", HumanSkinModelType::slim);
		human_skins.pushCtor("Marisa Kirisame", "minecraft_skins/touhou_marisa", HumanSkinModelType::slim);
		human_skins.pushCtor("Tsumi-bukuro", "minecraft_skins/touhou_tsumi_bukuro");
	}

	HumanSkin& getHumanSkin(HumanSkinId skin_id)
	{
		if(skin_id >= human_skins.size()) formatFatalError("Invalid Minecraft human skin ID %", skin_id);
		return human_skins[skin_id];
	}
}

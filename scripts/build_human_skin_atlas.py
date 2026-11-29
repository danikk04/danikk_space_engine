"""Pack the bundled human skins into the atlas used by the batch renderer."""

from pathlib import Path

from PIL import Image


def main():
    directory = Path(__file__).resolve().parents[1] / "data/textures/minecraft_skins"
    # Slots match HumanSkinId. Slot zero contains one color texel per HumanPart.
    skins = (
        "medium-loadout-marpat-woodland-14906056-e1810",
        "touhou_reimu",
        "touhou_marisa",
        "touhou_tsumi_bukuro",
    )
    colors = (
        (0.65, 0.43, 0.28),
        (0.15, 0.35, 0.45),
        (0.15, 0.35, 0.45),
        (0.15, 0.35, 0.45),
        (0.12, 0.15, 0.26),
        (0.12, 0.15, 0.26),
    )
    size = 64
    tile_size = size + 2
    atlas = Image.new("RGBA", (tile_size * (len(skins) + 1), tile_size))
    for part, color in enumerate(colors):
        atlas.putpixel((part + 1, 1), (*[round(channel * 255) for channel in color], 255))
    for slot, name in enumerate(skins, 1):
        with Image.open(directory / f"{name}.png") as image:
            if image.size != (size, size):
                raise ValueError(f"Expected a 64×64 skin: {image.filename}")
            skin = image.convert("RGBA")
        for y in range(tile_size):
            for x in range(tile_size):
                source = (min(max(x - 1, 0), size - 1), min(max(y - 1, 0), size - 1))
                atlas.putpixel((slot * tile_size + x, y), skin.getpixel(source))
    atlas.save(directory / "human_skin_atlas.png")


if __name__ == "__main__":
    main()

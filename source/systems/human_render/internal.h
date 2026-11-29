#pragma once

#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/systems/human/inventory.h>

namespace danikk_space_engine::human_render_internal
{
	const DefaultVertex* getPartVertices(HumanPart part, bool slim, bool overlay);
	HumanSkinId getMinecraftAppearanceSkinId(const HumanState& human);
	void getMinecraftPartMatrices(const HumanState& human, bool slim, const mat4& feet_matrix, mat4 (&body)[6], mat4 (&overlay)[6]);
	void drawEquippedWeapons(const InventoryComponent& inventory, const HumanState& human, const mat4& body_matrix);
}

#pragma once

#include <danikk_space_engine/gui/system/data.h>

namespace danikk_space_engine
{
	class GUISystem
	{
		DynamicArray<GUIElementData> elements;

		friend GUISystem& getGUISystem();
		GUISystem();
		void recalculateLayout(GUIElementId id);
		void renderElement(GUIElementId id);
		void renderText(GUIElementId id);
		void renderRectangle(GUIElementId id);
		void renderGrid(GUIElementId id);
		void handleClick(GUIElementId id, bool is_pushed);
	public:
		GUISystem(const GUISystem&) = delete;
		GUISystem& operator=(const GUISystem&) = delete;

		void init();
		void shutdown();
		GUIElementId createElement(GUIElementType type = GUIElementType::container);
		GUIElementData& getElement(GUIElementId id);
		GUITextData& getText(GUIElementId id);
		GUIRectangleData& getRectangle(GUIElementId id);
		GUIGridData& getGrid(GUIElementId id);
		void drawRectangle(const GUIRectangleData& rectangle, const vec2& position, const vec2& size);
		void addChild(GUIElementId parent_id, GUIElementId child_id);
		void processInput();
		void render();
	};

	GUISystem& getGUISystem();
}

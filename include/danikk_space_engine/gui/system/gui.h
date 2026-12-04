#pragma once

#include <danikk_space_engine/gui/system/data.h>
#include <danikk_space_engine/gui/system/renderer.h>

namespace danikk_space_engine
{
	class GUISystem
	{
		DynamicArray<GUIElementData> elements;
		GUIRenderer renderer;

		friend GUISystem& getGUISystem();
		GUISystem() = default;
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
		void drawText(const String& text, vec2 position_px, vec2 size_px, const TextStyle& style);
		void flushDrawCommands();
		void processInput();
		void render();
	};

	GUISystem& getGUISystem();
}

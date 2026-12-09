#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_framework/string.h>
#include <memory>

namespace danikk_space_engine
{
	struct GUIRegistryImpl;
	/// @brief Manages the debug overlay, HUD panels, message list, hotbar, and world-action catalog.
	///
	/// The debug overlay reports FPS, process memory, camera speed,
	/// signed heights above sea level and terrain, and camera position. Process memory is sampled at roughly one-second
	/// intervals; a zero reading is displayed as unavailable.
	class GUIRegistry
	{
		std::unique_ptr<GUIRegistryImpl> data;
	public:
		GUIRegistry();
		~GUIRegistry();
		GUIRegistry(const GUIRegistry&) = delete;
		GUIRegistry& operator=(const GUIRegistry&) = delete;
	private:
		/// @brief Defines GUI styles and elements using the controller's action catalog.
		void define();
		/// @brief Adds the GUI hierarchy to the engine GUI root.
		void compose();
		void layout();
		/// @brief Binds GUI panels and previews to their source callbacks and singleton systems.
		void bind();
		/// @brief Refreshes visible actions and category highlighting in the world-action menu.
		void refreshWorldActionCatalog();
		void drawHotbarCell(uint32 index, vec2 position, vec2 size);
		void drawWorldActionCategoryCell(uint32 index, vec2 position, vec2 size);
		void drawWorldActionItemCell(uint32 index, vec2 position, vec2 size);
		void drawProfilerTabCell(uint32 index, vec2 position, vec2 size);
		void drawProfilerLoadBar(uint32 index, vec2 position, vec2 size);
		void drawProfilerFunctionCell(uint32 index, vec2 position, vec2 size);
		vec4 profilerFunctionColor(size_t index) const;
		void selectHotbarCell(uint32 index);
		void selectWorldActionCategory(uint32 index);
		void selectWorldActionItem(uint32 index);
		void closeWorldActionCatalog();
		void selectProfilerTab(uint32 index);
		void updateProfilerWindow();
		/// @brief Ages messages, removes expired entries, and refreshes the visible list.
		void updateMessages(float dt);
	public:
		/// @brief Defines, composes, and binds the GUI using initialized systems.
		void init();

		/// @brief Advances GUI state and refreshes debug text, hotbar selection, catalog visibility, and sampled memory.
		///
		/// Samples process memory when the accumulated target-frame delay reaches one second, then
		/// builds one multiline string containing FPS, RAM in MiB,
		/// camera speed in m/s, signed heights above sea level and terrain, and camera position truncated to hundredths. A zero memory sample is
		/// shown as unavailable. Bound sources provide current world values without requiring a copied per-frame data structure.
		/// GUI controls apply their specific controller operations directly from their callbacks.
		void tick();

		/// @brief Shows the active world-action text during play. An empty string hides the panel.
		void setWorldActionInfo(danikk_framework::String text);

		/// @brief Adds a player-facing message at the top of the on-screen list.
		/// @param text Message text; the message remains visible for ten seconds.
		void addMessage(const danikk_framework::String& text);
	};

	extern GUIRegistry gui_registry;
}

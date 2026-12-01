#pragma once

#include <danikk_framework/string.h>
#include <memory>

namespace danikk_space_engine
{
	class ControllerSystem;
	class World;
	struct GUIData;
	/**
	 * @brief Manages the debug overlay, HUD panels, message list, hotbar, and world-action catalog.
	 *
	 * The debug overlay reports FPS, process memory, camera speed,
	 * signed heights above sea level and terrain, and camera position. Process memory is sampled at roughly one-second
	 * intervals; a zero reading is displayed as unavailable.
	 */
	class GUI
	{
		std::unique_ptr<GUIData> data;
	public:
		GUI();
		~GUI();
		GUI(const GUI&) = delete;
		GUI& operator=(const GUI&) = delete;
	private:
		/** @brief Defines GUI styles and elements using the controller's action catalog. */
		void define(ControllerSystem& controller);
		/** @brief Adds the GUI hierarchy to the engine GUI root. */
		void compose();
		/** @brief Binds GUI panels and previews to the application's World systems. */
		void bind(World& world);
		/** @brief Refreshes visible actions and category highlighting in the world-action menu. */
		void refreshWorldActionCatalog();
		/** @brief Ages messages, removes expired entries, and refreshes the visible list. */
		void updateMessages(float dt);
	public:
		/** @brief Defines, composes, and binds the GUI using the initialized World. */
		void init(World& world);

		/**
		 * @brief Advances GUI state and refreshes debug text, hotbar selection, catalog visibility, and sampled memory.
		 *
		 * Samples process memory when the accumulated target-frame delay reaches one second, then
		 * builds one multiline string containing FPS, RAM in MiB,
		 * camera speed in m/s, signed heights above sea level and terrain, and camera position truncated to hundredths. A zero memory sample is
		 * shown as unavailable. Bound sources provide current world values without making the GUI
		 * depend on World or requiring a copied per-frame data structure. GUI controls apply their specific controller operations directly from their callbacks.
		 */
		void tick();

		/** @brief Shows the active world-action text during play. An empty string hides the panel. */
		void setWorldActionInfo(danikk_framework::String text);

		/**
		 * @brief Adds a player-facing message at the top of the on-screen list.
		 * @param text Message text; the message remains visible for ten seconds.
		 */
		void addMessage(const danikk_framework::String& text);
	};

	extern GUI gui;
}

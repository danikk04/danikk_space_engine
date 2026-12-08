#pragma once

#include <danikk_space_engine/core/frame_loop.h>
#include <danikk_space_engine/core/tick_loop.h>
#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class Runtime
	{
	public:
		~Runtime();
		Runtime(const Runtime&) = delete;
		Runtime& operator=(const Runtime&) = delete;

		void start();
		void tick();
		void render();

		float gameTime() const;
		uint32 getTimeStampMsFrame() const;
		uint32 getTimeStampMsTick() const;
		float getTimeFactor() const;
		uint32 getFPS() const;
		uint32 getTPS() const;
		uint32 getTargetFPS() const;
		float getTargetFrameDelay() const;
		uint64 frameCount() const;

	private:
		friend Runtime& getRuntime();

		Runtime();
		static void recordFrameRenderers(VkCommandBuffer command_buffer, const VkExtent2D& extent);
		static void prepareFrameRenderers(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);
		static void updateFramePipelines(bool is_rebuilding);

		FrameLoop frame_loop;
		TickLoop tick_loop;
	};

	Runtime& getRuntime();
}

#pragma once

namespace danikk_space_engine::internal
{
	/** @brief Records a Mesh transition from no OpenGL buffers to an allocated buffer set. */
	void recordMeshResourcesAllocated();
	/** @brief Records a Mesh transition from an allocated buffer set to no OpenGL buffers. */
	void recordMeshResourcesReleased();
	/** @brief Records one submitted OpenGL draw command. */
	void recordDrawCall();
}

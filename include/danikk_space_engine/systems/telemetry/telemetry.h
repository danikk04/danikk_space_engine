#pragma once

#include <danikk_space_engine/systems/telemetry/mesh_generation.h>
#include <danikk_space_engine/systems/telemetry/profiling.h>
#include <danikk_space_engine/systems/telemetry/watcher.h>

namespace danikk_space_engine
{
	using namespace danikk_framework;

	/**
	 * @brief Provides access to profiling and mesh-generation telemetry subsystems.
	 *
	 * Frame lifecycle calls are forwarded to both child subsystems. CPU profile
	 * reports are emitted only when a frame exceeds 30 ms or average FPS is below
	 * 40; nested scope times include child scopes.
	 */
	class TelemetrySystem
	{
	public:
		/** @brief CPU function timing and hierarchical report subsystem. */
		ProfilingSystem profiling_system;
		/** @brief Mesh-specific counters, snapshots, and event-triggered logging. */
		MeshGenerationTelemetry mesh_generation_telemetry;
		TelemetrySystem();
		/** @brief Disabled so process-wide telemetry state cannot be accidentally copied. */
		TelemetrySystem(const TelemetrySystem&) = delete;
		/** @brief Disabled for the same singleton-state ownership reason as copy construction. */
		TelemetrySystem& operator=(const TelemetrySystem&) = delete;

		/**
		 * @brief Records the start time of the frame used for stall detection.
		 * @note Per-scope counters are rolled over in endTick(), not here.
		 */
		void beginTick();

		/**
		 * @brief Accumulates this frame and emits a CPU profile at interval boundaries.
		 * @param force_report Flushes an explicit measurement interval regardless of wall time or frame rate.
		 *
		 * Mesh telemetry is accumulated independently and can be explicitly reported
		 * through mesh_generation_telemetry.report(). Scope counters are aggregated on the main thread.
		 * Once the interval elapses,
		 * the report is suppressed unless a frame took over 30 ms or average FPS
		 * was below 40. Interval counters reset even when logging is suppressed.
		 */
		void endTick(bool force_report = false);
		/**
		 * @brief Changes the aggregation and logging interval.
		 * @param milliseconds Requested interval; zero is clamped to 1 ms.
		 */
		void setReportIntervalMilliseconds(uint64 milliseconds);
	};

}


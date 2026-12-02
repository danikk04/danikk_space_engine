#pragma once

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
    class Shader
    {
        /** @brief Linked OpenGL program owned by this instance, or zero when unloaded. */
        uint32 program_handle = 0;
    private:
		uint32 handle() const;
    public:
        Shader() = default;
		~Shader();

        Shader(const Shader&) = delete;

        Shader(Shader&&) = delete;

        void load(const char* name);

		Shader& operator=(const Shader&) = delete;

		Shader& operator=(Shader&&) = delete;

        void use(bool force = false);

        void unuse();
    };
}

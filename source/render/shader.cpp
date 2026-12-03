#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_framework/array.h>
#include <filesystem>
#include <danikk_framework/format.h>
#include <glad/glad.h>

namespace danikk_space_engine
{
	using namespace internal;
	using namespace danikk_framework;

    static constexpr uint GL_LOG_SIZE = 256;
    static uint last_shader = 0;

    static constexpr const char* shader_layout = "#version 460 core\n";

    uint32 Shader::handle() const
    {
		return program_handle;
    }

    Shader::~Shader()
    {
		if(program_handle != 0)
		{
			if(last_shader == program_handle)
			{
				last_shader = 0;
			}
			const uint32 released_program = program_handle;
			glDeleteProgram(released_program);
			program_handle = 0;
		}
    }

    static inline const char* glShaderTypeToFileExt(uint type)
    {
    	if(type == GL_VERTEX_SHADER)
    	{
    		return "vert";
    	}
    	else if (type == GL_FRAGMENT_SHADER)
    	{
    		return "frag";
    	}
    	assert(type == GL_VERTEX_SHADER || type == GL_FRAGMENT_SHADER);
    	return "";
    }

	static size_t skipDirectiveWhitespace(const String& line, size_t position)
	{
		while(position < line.size() && (line[position] == ' ' || line[position] == '\t' || line[position] == '\r'))
		{
			++position;
		}
		return position;
	}

	// Track comments across lines so a commented-out include remains ordinary source.
	static size_t firstShaderToken(const String& line, bool& in_block_comment)
	{
		size_t first = String::npos;
		char quote = '\0';
		for(size_t position = 0; position < line.size(); ++position)
		{
			const char current = line[position];
			const char next = position + 1 < line.size() ? line[position + 1] : '\0';
			if(in_block_comment)
			{
				if(current == '*' && next == '/')
				{
					in_block_comment = false;
					++position;
				}
				continue;
			}
			if(quote != '\0')
			{
				if(current == quote)
				{
					quote = '\0';
				}
				continue;
			}
			if(current == '/' && next == '/')
			{
				break;
			}
			if(current == '/' && next == '*')
			{
				in_block_comment = true;
				++position;
				continue;
			}
			if(first == String::npos && current != ' ' && current != '\t' && current != '\r')
			{
				first = position;
			}
			if(first != String::npos && line[first] == '#' && (current == '"' || current == '<'))
			{
				quote = current == '<' ? '>' : current;
			}
		}
		return first;
	}

	static String resolveShaderInclude(const String& parent, const String& name)
	{
		const std::filesystem::path relative(name.c_string());
		const std::filesystem::path resolved = (std::filesystem::path(parent.c_string()).parent_path() / relative).lexically_normal();
		if(relative.has_root_path() || resolved.empty() || *resolved.begin() == "..")
		{
			formatFatalError("Shader include % escapes the shader directory in %", name, parent);
		}
		return String(resolved.generic_string());
	}

	static void expandShaderSource(const String& source, const String& path, uint source_id, String& output,
		Array<String, 32>& include_stack, DynamicArray<String>& source_paths)
	{
		if(include_stack.size() == include_stack.capacity())
		{
			formatFatalError("Shader include nesting limit exceeded at %", path);
		}
		for(const String& parent : include_stack)
		{
			if(parent == path)
			{
				formatFatalError("Cyclic shader include of % from %", path, include_stack[include_stack.size() - 1]);
			}
		}
		include_stack.push(path);
		bool in_block_comment = false;
		uint line_number = 1;
		for(size_t start = 0; start < source.size(); ++line_number)
		{
			const size_t newline = source.find('\n', start);
			const size_t end = newline == String::npos ? source.size() : newline;
			const String line(source.data() + start, end - start);
			start = end + 1;
			const size_t token = firstShaderToken(line, in_block_comment);
			const size_t directive = token == String::npos ? token : skipDirectiveWhitespace(line, token + 1);
			constexpr size_t include_length = sizeof("include") - 1;
			size_t argument = directive;
			if(token != String::npos && line[token] == '#' && line.compare(directive, include_length, "include") == 0)
			{
				argument = skipDirectiveWhitespace(line, directive + include_length);
			}
			if(argument == directive || (argument < line.size() && line[argument] != '"' && line[argument] != '<'))
			{
				output << line << '\n';
				continue;
			}
			if(argument >= line.size())
			{
				formatFatalError("Missing shader include name in % at line %", path, line_number);
			}
			const char opening = line[argument];
			const size_t closing = line.find(opening == '<' ? '>' : '"', argument + 1);
			if(closing == String::npos || closing == argument + 1)
			{
				formatFatalError("Invalid shader include in % at line %", path, line_number);
			}

			const String name(line.data() + argument + 1, closing - argument - 1);
			String include_path = resolveShaderInclude(path, name);
			String asset_path("shaders/");
			asset_path << include_path;
			DataLoader& data_loader = getDataLoader();
			data_loader.getPath() = asset_path;
			if(!data_loader.loadData())
			{
				formatFatalError("Cannot load shader include % in % at line %", include_path, path, line_number);
			}
			MemoryBuffer& data_buffer = data_loader.getDataBuffer();
			String included_source(data_buffer.data(), data_buffer.size());
			const uint include_id = static_cast<uint>(source_paths.size());
			source_paths.push(include_path);
			output.append(line.data(), token);
			output << '\n';
			formatAppend(output, "#line 1 %\n", include_id);
			expandShaderSource(included_source, include_path, include_id, output, include_stack, source_paths);
			formatAppend(output, "#line % %\n", line_number, source_id);
			output.append(line.data() + closing + 1, line.size() - closing - 1);
			output << '\n';
		}
		include_stack.pop();
	}

    static uint compileShader(const char* shader_name, uint type)
    {
		uint shader;
		String path(shader_name);
		path << '.' << glShaderTypeToFileExt(type);
		String shader_process_buffer(shader_layout);
		Array<String, 32> include_stack;
		DynamicArray<String> source_paths;
		source_paths.push(path);
		shader_process_buffer << "#line 1 0\n";
		MemoryBuffer& data_buffer = getDataLoader().getDataBuffer();
		const String source(data_buffer.data(), data_buffer.size());
		expandShaderSource(source, path, 0, shader_process_buffer, include_stack, source_paths);

    	int success;
        char infoLog[GL_LOG_SIZE];
        const char* code = shader_process_buffer.c_string();

		shader = glCreateShader(type);
		glShaderSource(shader, 1, (const GLchar* const*)&code, NULL);
		glCompileShader(shader);
		glGetShaderiv(shader, GL_COMPILE_STATUS, &success);

        if (!success)
        {
			glGetShaderInfoLog(shader, GL_LOG_SIZE, NULL, infoLog);

			for(size_t index = 0; index < source_paths.size(); ++index)
			{
				formatLogFatal("Shader source %: %", index, source_paths[index]);
			}
			formatLogFatal("log:%", infoLog);
			formatLogFatal("code:%", code);
			formatFatalError("Cant compile shader  %.%\n", shader_name, glShaderTypeToFileExt(type));
        }

    	return shader;
    }

    void Shader::load(const char* name)
    {
		if(program_handle != 0)
		{
			if(last_shader == program_handle)
			{
				last_shader = 0;
			}
			const uint32 released_program = program_handle;
			glDeleteProgram(released_program);
			program_handle = 0;
		}
		formatLogInfo("Loading shader: %", name);

		DataLoader& data_loader = getDataLoader();
		String& asset_path = data_loader.getPath();
		asset_path.clear();
		asset_path << "shaders/" << name << ".vert";
		if(!data_loader.loadData())
		{
			formatFatalError("Cant load shader file %\n", asset_path);
		}
		const uint32 vertex_shader = compileShader(name, GL_VERTEX_SHADER);

		asset_path.clear();
		asset_path << "shaders/" << name << ".frag";
		if(!data_loader.loadData())
		{
			glDeleteShader(vertex_shader);
			formatFatalError("Cant load shader file %\n", asset_path);
		}
		const uint32 fragment_shader = compileShader(name, GL_FRAGMENT_SHADER);

		uint32 program = 0;
		int success = 0;
		char info_log[GL_LOG_SIZE];
		program = glCreateProgram();
		glAttachShader(program, vertex_shader);
		glAttachShader(program, fragment_shader);
		glLinkProgram(program);
		glGetProgramiv(program, GL_LINK_STATUS, &success);
		glDetachShader(program, vertex_shader);
		glDetachShader(program, fragment_shader);
		glDeleteShader(vertex_shader);
		glDeleteShader(fragment_shader);

		if(!success)
		{
			glGetProgramInfoLog(program, GL_LOG_SIZE, NULL, info_log);
			glDeleteProgram(program);
			formatLogFatal("log:%", info_log);
			formatFatalError("Cant link shader  %\n", name);
		}

		program_handle = program;
    }

    void Shader::use(bool force)
    {
    	uint current_handle = handle();
    	if(last_shader != current_handle || force)
    	{
            glUseProgram(current_handle);
            last_shader = current_handle;
    	}
    }

    void Shader::unuse()
    {
    	last_shader = 0;
		glUseProgram(0);
    }
}

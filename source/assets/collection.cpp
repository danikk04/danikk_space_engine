#include <glad/glad.h>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/item/definition.h>
#include <danikk_framework/static_string.h>
#include <danikk_space_engine/render/dynamic_mesh.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>

namespace danikk_space_engine
{
	StaticAssetCollection& getStaticAssetCollection()
	{
		static StaticAssetCollection collection;
		return collection;
	}

	/**
	 * @brief Initializes global render assets and the item and human-definition catalogs.
	 *
	 * Must run after the graphics context and asset paths are initialized.
	 */
	void StaticAssetCollection::load()
	{
		DynamicMesh<DefaultVertex> dynamic_quad_mesh = DynamicMesh<DefaultVertex>(
			{
				DefaultVertex(0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f),
				DefaultVertex(0.5f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f),
				DefaultVertex(-0.5f, -0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f),
				DefaultVertex(-0.5f, 0.5f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f),
			},
			{
				0, 3, 2,
				2, 1, 0,
			});
		dynamic_quad_mesh.setDataToMesh(quad_mesh);
		DefaultVertex::setAttributes();

		static const uint8 white_pixel[] = {255, 255, 255, 255};
		white_texture.free();
		white_texture.handle() = danikk_space_engine::internal::glGenTexture();
		glBindTexture(GL_TEXTURE_2D, white_texture.handle());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white_pixel);
		glBindTexture(GL_TEXTURE_2D, 0);

    	base2d_shader.load("base2d");
    	base3d_shader.load("base3d");
		bullet_tracer_shader.load("bullet_tracer");
	    	base_font.load("archive");

    	setDefaultGUIShader(base2d_shader);
    	setDefaultFont(base_font);

		loadItemCatalog();
		loadHumanDefinition(human_definition);
		container_texture.load("container");
	}
}

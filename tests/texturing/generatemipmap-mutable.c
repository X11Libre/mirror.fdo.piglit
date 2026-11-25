/*
 * Copyright © 2026 Timothy Arceri
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * \file generatemipmap-mutable.c
 *
 * Test that glGenerateMipmap() replaces the levels of mutable textures that
 * already have images defined for them.  Section 8.14.4 (Manual Mipmap
 * Generation) of the OpenGL 4.6 Core spec says:
 *
 *    "Mipmap generation replaces texture image levels levelbase + 1 through
 *    q with images derived from the levelbase image, regardless of their
 *    previous contents."
 *
 * The sizes are ones where an implementation can't work out the size of the
 * base level from the size of the last level, because that level is 1 texel
 * wide or high, or is odd.  Mesa left such textures without storage for the
 * complete texture, and glGenerateMipmap() then returned without doing
 * anything.  Array textures also check that the number of layers isn't
 * treated as a size that is minified.
 *
 * Each layer (or cube map face) of the base level is filled with green or
 * blue and all other levels are filled with red.  The window shows one
 * column per level and one row per layer or face, none of them should be red
 * or black.
 */

#include "piglit-util-gl.h"

struct test_case {
	GLenum target;
	/* Cube maps for cube map arrays, the height is 1 for 1D arrays. */
	int width, height, layers;
	int base_level;
	/* The levels that are defined, not counting the base level. */
	enum { ALL_LEVELS, NO_LEVELS, WRONG_SIZE_LEVEL } levels;
};

#define CASE(name, ...) \
	{ name, name, test_mipmap, &(struct test_case) { __VA_ARGS__ } }

static enum piglit_result test_mipmap(void *data);
static enum piglit_result test_fbo(void *data);

static const struct piglit_subtest subtests[] = {
	CASE("1d-array 3x2", GL_TEXTURE_1D_ARRAY, 3, 1, 2),
	CASE("1d-array 5x3", GL_TEXTURE_1D_ARRAY, 5, 1, 3),
	CASE("1d-array base-level 3x2",
	     GL_TEXTURE_1D_ARRAY, 3, 1, 2, 1, ALL_LEVELS),
	CASE("1d-array base-level-only 3x2",
	     GL_TEXTURE_1D_ARRAY, 3, 1, 2, 1, NO_LEVELS),
	CASE("1d-array wrong-size-level 8x2",
	     GL_TEXTURE_1D_ARRAY, 8, 1, 2, 0, WRONG_SIZE_LEVEL),
	CASE("2d-array 1x16x1", GL_TEXTURE_2D_ARRAY, 1, 16, 1),
	CASE("2d-array 1x16x5", GL_TEXTURE_2D_ARRAY, 1, 16, 5),
	CASE("2d-array 16x1x5", GL_TEXTURE_2D_ARRAY, 16, 1, 5),
	CASE("2d-array 2x2x2", GL_TEXTURE_2D_ARRAY, 2, 2, 2),
	CASE("2d-array 3x4x2", GL_TEXTURE_2D_ARRAY, 3, 4, 2),
	CASE("2d-array 3x97x2", GL_TEXTURE_2D_ARRAY, 3, 97, 2),
	CASE("2d-array 8x8x5", GL_TEXTURE_2D_ARRAY, 8, 8, 5),
	CASE("2d-array base-level 1x16x2",
	     GL_TEXTURE_2D_ARRAY, 1, 16, 2, 1, ALL_LEVELS),
	CASE("2d-array base-level-only 1x16x2",
	     GL_TEXTURE_2D_ARRAY, 1, 16, 2, 1, NO_LEVELS),
	CASE("2d-array wrong-size-level 8x8x2",
	     GL_TEXTURE_2D_ARRAY, 8, 8, 2, 0, WRONG_SIZE_LEVEL),
	CASE("2d 1x16", GL_TEXTURE_2D, 1, 16, 1),
	CASE("2d 2x2", GL_TEXTURE_2D, 2, 2, 1),
	CASE("2d base-level 1x16", GL_TEXTURE_2D, 1, 16, 1, 1, ALL_LEVELS),
	CASE("2d base-level-only 1x16",
	     GL_TEXTURE_2D, 1, 16, 1, 1, NO_LEVELS),
	CASE("2d wrong-size-level 8x8",
	     GL_TEXTURE_2D, 8, 8, 1, 0, WRONG_SIZE_LEVEL),
	CASE("cube-array 2x2x1", GL_TEXTURE_CUBE_MAP_ARRAY, 2, 2, 1),
	CASE("cube-array 3x3x2", GL_TEXTURE_CUBE_MAP_ARRAY, 3, 3, 2),
	CASE("cube-array base-level 3x3x2",
	     GL_TEXTURE_CUBE_MAP_ARRAY, 3, 3, 2, 1, ALL_LEVELS),
	CASE("cube-array base-level-only 3x3x2",
	     GL_TEXTURE_CUBE_MAP_ARRAY, 3, 3, 2, 1, NO_LEVELS),
	CASE("cube-array wrong-size-level 8x8x1",
	     GL_TEXTURE_CUBE_MAP_ARRAY, 8, 8, 1, 0, WRONG_SIZE_LEVEL),
	{ "2d-array fbo 2x2x2", "2d-array fbo 2x2x2", test_fbo, NULL },
	{ NULL }
};

static const struct piglit_gl_test_config *piglit_config;

PIGLIT_GL_TEST_CONFIG_BEGIN

	piglit_config = &config;
	config.subtests = subtests;
	config.supports_gl_compat_version = 31;
	config.supports_gl_core_version = 31;
	config.window_visual = PIGLIT_GL_VISUAL_RGBA | PIGLIT_GL_VISUAL_DOUBLE;
	config.khr_no_error_support = PIGLIT_NO_ERRORS;

PIGLIT_GL_TEST_CONFIG_END

static const float red[4] = { 1, 0, 0, 1 };
static const float green[4] = { 0, 1, 0, 1 };
static const float blue[4] = { 0, 0, 1, 1 };

static GLuint prog_1d_array, prog_2d, prog_2d_array, prog_cube_array;

static const float *
layer_color(int layer)
{
	return layer % 2 ? blue : green;
}

static int
num_slices(GLenum target, int layers)
{
	return target == GL_TEXTURE_CUBE_MAP_ARRAY ? layers * 6 : layers;
}

static void
define_level(GLenum target, int level, int width, int height, int layers,
	     bool is_base)
{
	const int num_texels = width * height;
	const int slices = num_slices(target, layers);
	float *data = malloc(num_texels * slices * 4 * sizeof(float));

	for (int i = 0; i < num_texels * slices; i++) {
		memcpy(&data[i * 4],
		       is_base ? layer_color(i / num_texels) : red,
		       sizeof(red));
	}

	switch (target) {
	case GL_TEXTURE_1D_ARRAY:
		glTexImage2D(target, level, GL_RGBA8, width, layers,
			     0, GL_RGBA, GL_FLOAT, data);
		break;
	case GL_TEXTURE_2D:
		glTexImage2D(target, level, GL_RGBA8, width, height,
			     0, GL_RGBA, GL_FLOAT, data);
		break;
	default:
		glTexImage3D(target, level, GL_RGBA8, width, height, slices,
			     0, GL_RGBA, GL_FLOAT, data);
		break;
	}

	free(data);
}

static GLuint
program_for_target(GLenum target)
{
	switch (target) {
	case GL_TEXTURE_1D_ARRAY:
		return prog_1d_array;
	case GL_TEXTURE_2D:
		return prog_2d;
	case GL_TEXTURE_2D_ARRAY:
		return prog_2d_array;
	default:
		return prog_cube_array;
	}
}

static enum piglit_result
test_mipmap(void *data)
{
	const struct test_case *t = data;
	const int slices = num_slices(t->target, t->layers);
	int num_levels = 1;
	while (MAX2(t->width, t->height) >> num_levels)
		num_levels++;

	const int cell_w = piglit_width / num_levels;
	const int cell_h = piglit_height / slices;
	const GLuint prog = program_for_target(t->target);
	bool pass = true;
	GLuint tex;

	if (!prog)
		return PIGLIT_SKIP;

	glGenTextures(1, &tex);
	glBindTexture(t->target, tex);
	glTexParameteri(t->target, GL_TEXTURE_BASE_LEVEL, t->base_level);

	define_level(t->target, t->base_level, t->width, t->height,
		     t->layers, true);

	if (t->levels == ALL_LEVELS) {
		for (int i = 1; i < num_levels; i++) {
			define_level(t->target, t->base_level + i,
				     MAX2(t->width >> i, 1),
				     MAX2(t->height >> i, 1),
				     t->layers, false);
		}
	} else if (t->levels == WRONG_SIZE_LEVEL) {
		define_level(t->target, t->base_level + 1, 1, 1, t->layers,
			     false);
	}

	glGenerateMipmap(t->target);
	pass = piglit_check_gl_error(GL_NO_ERROR) && pass;

	glTexParameteri(t->target, GL_TEXTURE_MIN_FILTER,
			GL_NEAREST_MIPMAP_NEAREST);
	glTexParameteri(t->target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	glClearColor(0.5, 0.5, 0.5, 1.0);
	glClear(GL_COLOR_BUFFER_BIT);

	glUseProgram(prog);
	piglit_ortho_uniform(glGetUniformLocation(prog, "proj"),
			     piglit_width, piglit_height);

	for (int layer = 0; layer < slices; layer++) {
		for (int level = 0; level < num_levels; level++) {
			glUniform1f(glGetUniformLocation(prog, "level"),
				    level);
			glUniform1f(glGetUniformLocation(prog, "layer"),
				    layer);
			piglit_draw_rect_tex(level * cell_w, layer * cell_h,
					     cell_w, cell_h, 0, 0, 1, 1);
		}
	}

	for (int layer = 0; layer < slices; layer++) {
		for (int level = 0; level < num_levels; level++) {
			if (!piglit_probe_rect_rgba(level * cell_w,
						    layer * cell_h,
						    cell_w, cell_h,
						    layer_color(layer))) {
				printf("  base level + %d, layer %d\n",
				       level, layer);
				pass = false;
			}
		}
	}

	glDeleteTextures(1, &tex);

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

/* Attaching a layer of such a texture must give a complete framebuffer, as
 * RGBA8 is color-renderable.  See section 9.4.3 (Required Framebuffer
 * Formats) of the OpenGL 4.6 Core spec.
 */
static enum piglit_result
test_fbo(void *data)
{
	bool pass = true;
	GLuint tex, fbo;
	GLenum status;

	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
	define_level(GL_TEXTURE_2D_ARRAY, 0, 2, 2, 2, true);
	define_level(GL_TEXTURE_2D_ARRAY, 1, 1, 1, 2, false);

	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, tex,
				  0, 1);

	status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (status != GL_FRAMEBUFFER_COMPLETE) {
		printf("Framebuffer status: %s\n",
		       piglit_get_gl_enum_name(status));
		pass = false;
	} else {
		pass = piglit_probe_rect_rgba(0, 0, 2, 2, layer_color(1));
	}

	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);
	glDeleteFramebuffers(1, &fbo);
	glDeleteTextures(1, &tex);

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

static GLuint
build_program(const char *extension, const char *sampler, const char *coord)
{
	static const char vs[] =
		"#version 140\n"
		"in vec4 piglit_vertex;\n"
		"in vec2 piglit_texcoord;\n"
		"out vec2 tc;\n"
		"uniform mat4 proj;\n"
		"void main()\n"
		"{\n"
		"	gl_Position = proj * piglit_vertex;\n"
		"	tc = piglit_texcoord;\n"
		"}\n";
	GLuint prog;
	char *fs;

	/* For cube map arrays "layer" is the layer-face, layer * 6 + face.
	 * face_dir() points at the given face, spread over most of it.
	 */
	(void)!asprintf(&fs,
		"#version 140\n"
		"%s"
		"in vec2 tc;\n"
		"out vec4 color;\n"
		"uniform %s tex;\n"
		"uniform float level;\n"
		"uniform float layer;\n"
		"vec3 face_dir(int face, vec2 c)\n"
		"{\n"
		"	c = c * 1.8 - 0.9;\n"
		"	if (face == 0) return vec3(1.0, c.y, c.x);\n"
		"	if (face == 1) return vec3(-1.0, c.y, c.x);\n"
		"	if (face == 2) return vec3(c.x, 1.0, c.y);\n"
		"	if (face == 3) return vec3(c.x, -1.0, c.y);\n"
		"	if (face == 4) return vec3(c.x, c.y, 1.0);\n"
		"	return vec3(c.x, c.y, -1.0);\n"
		"}\n"
		"void main()\n"
		"{\n"
		"	color = textureLod(tex, %s, level);\n"
		"}\n", extension, sampler, coord);

	prog = piglit_build_simple_program(vs, fs);
	free(fs);

	return prog;
}

void
piglit_init(int argc, char **argv)
{
	prog_1d_array = build_program("", "sampler1DArray",
				      "vec2(tc.x, layer)");
	prog_2d = build_program("", "sampler2D", "tc");
	prog_2d_array = build_program("", "sampler2DArray", "vec3(tc, layer)");

	if (piglit_is_extension_supported("GL_ARB_texture_cube_map_array")) {
		prog_cube_array = build_program(
			"#extension GL_ARB_texture_cube_map_array : require\n",
			"samplerCubeArray",
			"vec4(face_dir(int(layer) % 6, tc), floor(layer / 6.0))");
	}
}

enum piglit_result
piglit_display(void)
{
	enum piglit_result result =
		piglit_run_selected_subtests(subtests,
					     piglit_config->selected_subtests,
					     piglit_config->num_selected_subtests,
					     PIGLIT_SKIP);

	piglit_present_results();

	return result;
}

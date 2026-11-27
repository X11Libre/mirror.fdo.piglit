/*
 * Copyright © 2026 Timothy Arceri
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * \file fbo-base-level-1x1.c
 *
 * Each texture has a 1x1 image at a level above 0, and GL_TEXTURE_BASE_LEVEL
 * and GL_TEXTURE_MAX_LEVEL are set to that level so it is the only level
 * used.  That level is attached to a framebuffer.
 *
 * Level 0 is red and the 1x1 level is green.  The test:
 *
 *  - samples the texture, which should give green,
 *  - reads from the framebuffer, which should give green,
 *  - clears the framebuffer to blue,
 *  - samples the texture again, which should now give blue.
 *
 * In most subtests the 1x1 image is smaller than its level would be in a
 * normal mipmap chain from level 0, e.g. 1x1 at level 1 of an 8x8 texture.
 * Mesa then created the texture with the wrong size, and the framebuffer
 * used a different level from the one the texture was sampled from.
 */

#include "piglit-util-gl.h"

struct test_case {
	GLenum target;
	/* The size of level 0. The depth is the number of layers of a 2D
	 * array texture.
	 */
	int width, height, depth;
	int level;
};

#define CASE(name, ...) \
	{ name, name, test_level, &(struct test_case) { __VA_ARGS__ } }

static enum piglit_result test_level(void *data);

static const struct piglit_subtest subtests[] = {
	CASE("1d 8 level 3", GL_TEXTURE_1D, 8, 1, 1, 3),
	CASE("1d 1 level 1", GL_TEXTURE_1D, 1, 1, 1, 1),
	CASE("2d 2x2 level 1", GL_TEXTURE_2D, 2, 2, 1, 1),
	CASE("2d 8x8 level 1", GL_TEXTURE_2D, 8, 8, 1, 1),
	CASE("2d 64x64 level 2", GL_TEXTURE_2D, 64, 64, 1, 2),
	CASE("2d 16x1 level 2", GL_TEXTURE_2D, 16, 1, 1, 2),
	CASE("2d 1x1 level 1", GL_TEXTURE_2D, 1, 1, 1, 1),
	CASE("2d 1x1 level 3", GL_TEXTURE_2D, 1, 1, 1, 3),
	CASE("2d-array 8x8x2 level 1", GL_TEXTURE_2D_ARRAY, 8, 8, 2, 1),
	CASE("2d-array 1x1x3 level 2", GL_TEXTURE_2D_ARRAY, 1, 1, 3, 2),
	CASE("3d 8x8x2 level 1", GL_TEXTURE_3D, 8, 8, 2, 1),
	CASE("3d 1x1x1 level 1", GL_TEXTURE_3D, 1, 1, 1, 1),
	CASE("cube 8x8 level 1", GL_TEXTURE_CUBE_MAP, 8, 8, 1, 1),
	CASE("cube 1x1 level 2", GL_TEXTURE_CUBE_MAP, 1, 1, 1, 2),
	{ 0 },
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

static const float red[4] = { 1.0, 0.0, 0.0, 1.0 };
static const float green[4] = { 0.0, 1.0, 0.0, 1.0 };
static const float blue[4] = { 0.0, 0.0, 1.0, 1.0 };

static GLuint prog_1d, prog_2d, prog_2d_array, prog_3d, prog_cube;

static GLuint
build_program(const char *sampler, const char *coord)
{
	char *fs;
	GLuint prog;

	if (asprintf(&fs,
		     "#version 140\n"
		     "uniform %s tex;\n"
		     "uniform float layer;\n"
		     "out vec4 color;\n"
		     "void main()\n"
		     "{\n"
		     "	color = texture(tex, %s);\n"
		     "}\n",
		     sampler, coord) < 0)
		return 0;

	prog = piglit_build_simple_program(
		"#version 140\n"
		"in vec4 piglit_vertex;\n"
		"void main()\n"
		"{\n"
		"	gl_Position = piglit_vertex;\n"
		"}\n",
		fs);
	free(fs);

	return prog;
}

static GLuint
program_for_target(GLenum target)
{
	switch (target) {
	case GL_TEXTURE_1D:
		return prog_1d;
	case GL_TEXTURE_2D:
		return prog_2d;
	case GL_TEXTURE_2D_ARRAY:
		return prog_2d_array;
	case GL_TEXTURE_3D:
		return prog_3d;
	case GL_TEXTURE_CUBE_MAP:
		return prog_cube;
	default:
		assert(!"unexpected target");
		return 0;
	}
}

/* Define one level of the texture, filled with the given color. */
static void
define_level(GLenum target, int level, int width, int height, int depth,
	     const float *color)
{
	const int texels = width * height * depth;
	float *data = malloc(texels * 4 * sizeof(float));

	for (int i = 0; i < texels; i++)
		memcpy(&data[i * 4], color, 4 * sizeof(float));

	switch (target) {
	case GL_TEXTURE_1D:
		glTexImage1D(target, level, GL_RGBA8, width, 0, GL_RGBA,
			     GL_FLOAT, data);
		break;
	case GL_TEXTURE_2D:
		glTexImage2D(target, level, GL_RGBA8, width, height, 0,
			     GL_RGBA, GL_FLOAT, data);
		break;
	case GL_TEXTURE_2D_ARRAY:
	case GL_TEXTURE_3D:
		glTexImage3D(target, level, GL_RGBA8, width, height, depth, 0,
			     GL_RGBA, GL_FLOAT, data);
		break;
	case GL_TEXTURE_CUBE_MAP:
		for (int face = 0; face < 6; face++) {
			glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face,
				     level, GL_RGBA8, width, height, 0,
				     GL_RGBA, GL_FLOAT, data);
		}
		break;
	default:
		assert(!"unexpected target");
	}

	free(data);
}

/* Draw a 1x1 quad sampling the texture and check its color. */
static bool
check_sampled(const struct test_case *test, GLuint tex, int layer,
	      const float *expected)
{
	GLuint prog = program_for_target(test->target);

	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);
	glViewport(0, 0, piglit_width, piglit_height);
	glClearColor(0.0, 0.0, 0.0, 0.0);
	glClear(GL_COLOR_BUFFER_BIT);

	glUseProgram(prog);
	glUniform1i(glGetUniformLocation(prog, "tex"), 0);
	glUniform1f(glGetUniformLocation(prog, "layer"), layer);
	glBindTexture(test->target, tex);
	piglit_draw_rect(-1, -1, 2, 2);
	glUseProgram(0);

	return piglit_probe_pixel_rgba(0, 0, expected);
}

static enum piglit_result
test_level(void *data)
{
	const struct test_case *test = data;
	const int level = test->level;
	/* The layer that is attached to the framebuffer and sampled. */
	const int layer = test->target == GL_TEXTURE_2D_ARRAY ?
		test->depth - 1 : 0;
	bool pass = true;
	GLuint tex, fbo;
	GLenum status;

	glGenTextures(1, &tex);
	glBindTexture(test->target, tex);
	define_level(test->target, 0, test->width, test->height, test->depth,
		     red);
	/* Use a 1x1 image even when the level would be larger in a mipmap
	 * chain starting at level 0.
	 */
	define_level(test->target, level, 1, 1,
		     test->target == GL_TEXTURE_2D_ARRAY ? test->depth : 1,
		     green);
	glTexParameteri(test->target, GL_TEXTURE_BASE_LEVEL, level);
	glTexParameteri(test->target, GL_TEXTURE_MAX_LEVEL, level);
	glTexParameteri(test->target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(test->target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	if (!check_sampled(test, tex, layer, green)) {
		printf("  sampling the texture before attaching it\n");
		pass = false;
	}

	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	switch (test->target) {
	case GL_TEXTURE_1D:
		glFramebufferTexture1D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				       test->target, tex, level);
		break;
	case GL_TEXTURE_2D:
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				       test->target, tex, level);
		break;
	case GL_TEXTURE_CUBE_MAP:
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				       GL_TEXTURE_CUBE_MAP_POSITIVE_X, tex,
				       level);
		break;
	default:
		glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
					  tex, level, layer);
		break;
	}

	status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (status != GL_FRAMEBUFFER_COMPLETE) {
		printf("  framebuffer status %s\n",
		       piglit_get_gl_enum_name(status));
		pass = false;
	} else {
		glViewport(0, 0, 1, 1);
		if (!piglit_probe_pixel_rgba(0, 0, green)) {
			printf("  reading the attachment\n");
			pass = false;
		}

		glClearColor(blue[0], blue[1], blue[2], blue[3]);
		glClear(GL_COLOR_BUFFER_BIT);
		if (!piglit_probe_pixel_rgba(0, 0, blue)) {
			printf("  reading the attachment after clearing it\n");
			pass = false;
		}

		if (!check_sampled(test, tex, layer, blue)) {
			printf("  sampling the texture after clearing the "
			       "attachment\n");
			pass = false;
		}
	}

	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);
	glDeleteFramebuffers(1, &fbo);
	glDeleteTextures(1, &tex);

	if (!piglit_check_gl_error(GL_NO_ERROR))
		pass = false;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

void
piglit_init(int argc, char **argv)
{
	prog_1d = build_program("sampler1D", "0.5");
	prog_2d = build_program("sampler2D", "vec2(0.5)");
	prog_2d_array = build_program("sampler2DArray", "vec3(0.5, 0.5, layer)");
	prog_3d = build_program("sampler3D", "vec3(0.5)");
	prog_cube = build_program("samplerCube", "vec3(1.0, 0.0, 0.0)");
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

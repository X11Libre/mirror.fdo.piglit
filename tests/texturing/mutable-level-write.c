/*
 * Copyright © 2026 Timothy Arceri
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * \file mutable-level-write.c
 *
 * Test writing to level 1 of a mutable texture after the texture's storage
 * has been replaced while level 1 didn't fit the new storage.
 *
 * Level 1 is first defined with red, then one of these happens:
 *
 *  - level 0 is redefined with a smaller size, so level 1 no longer fits,
 *  - level 0 is redefined with a larger size, so level 1 no longer fits,
 *  - level 1 never fits level 0, and the texture is drawn with only level 0
 *    in use.
 *
 * Then all of level 1 is written with green using glTexSubImage2D(),
 * glCopyTexSubImage2D() or glCopyImageSubData(), and level 1 is drawn with
 * GL_TEXTURE_BASE_LEVEL and GL_TEXTURE_MAX_LEVEL set to 1.  It should be
 * green.
 *
 * Mesa wrote to level 0 of the old storage instead of level 1 in these
 * cases, so level 1 kept its old contents.
 */

#include "piglit-util-gl.h"

enum sequence { REDEFINE_SMALLER, REDEFINE_LARGER, DRAW_LEVEL_0 };
enum write { TEXSUBIMAGE, COPYTEXSUBIMAGE, COPYIMAGE };

struct test_case {
	enum sequence sequence;
	enum write write;
};

#define CASE(name, ...) \
	{ name, name, test_write, &(struct test_case) { __VA_ARGS__ } }

static enum piglit_result test_write(void *data);

static const struct piglit_subtest subtests[] = {
	CASE("redefine-smaller texsubimage", REDEFINE_SMALLER, TEXSUBIMAGE),
	CASE("redefine-smaller copytexsubimage",
	     REDEFINE_SMALLER, COPYTEXSUBIMAGE),
	CASE("redefine-smaller copyimage", REDEFINE_SMALLER, COPYIMAGE),
	CASE("redefine-larger texsubimage", REDEFINE_LARGER, TEXSUBIMAGE),
	CASE("redefine-larger copytexsubimage",
	     REDEFINE_LARGER, COPYTEXSUBIMAGE),
	CASE("redefine-larger copyimage", REDEFINE_LARGER, COPYIMAGE),
	CASE("draw-level-0 texsubimage", DRAW_LEVEL_0, TEXSUBIMAGE),
	CASE("draw-level-0 copytexsubimage", DRAW_LEVEL_0, COPYTEXSUBIMAGE),
	CASE("draw-level-0 copyimage", DRAW_LEVEL_0, COPYIMAGE),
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

static GLuint prog;

/* Define a level of the bound 2D texture, filled with the given color. */
static void
define_level(int level, int width, int height, const float *color)
{
	float *data = malloc(width * height * 4 * sizeof(float));

	for (int i = 0; i < width * height; i++)
		memcpy(&data[i * 4], color, 4 * sizeof(float));

	glTexImage2D(GL_TEXTURE_2D, level, GL_RGBA8, width, height, 0,
		     GL_RGBA, GL_FLOAT, data);
	free(data);
}

/* Draw the texture with only the given level in use. */
static void
draw_level(GLuint tex, int level, int width, int height)
{
	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);
	glViewport(0, 0, piglit_width, piglit_height);
	glClearColor(0.0, 0.0, 0.0, 0.0);
	glClear(GL_COLOR_BUFFER_BIT);

	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, level);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level);

	glUseProgram(prog);
	glViewport(0, 0, width, height);
	piglit_draw_rect(-1, -1, 2, 2);
	glUseProgram(0);
	glViewport(0, 0, piglit_width, piglit_height);
}

/* Write all of level 1 of the texture with green. */
static void
write_level_1(GLuint tex, enum write write, int width, int height)
{
	GLuint src_tex, fbo;

	switch (write) {
	case TEXSUBIMAGE: {
		float *data = malloc(width * height * 4 * sizeof(float));

		for (int i = 0; i < width * height; i++)
			memcpy(&data[i * 4], green, 4 * sizeof(float));

		glBindTexture(GL_TEXTURE_2D, tex);
		glTexSubImage2D(GL_TEXTURE_2D, 1, 0, 0, width, height,
				GL_RGBA, GL_FLOAT, data);
		free(data);
		break;
	}
	case COPYTEXSUBIMAGE:
	case COPYIMAGE:
		glGenTextures(1, &src_tex);
		glBindTexture(GL_TEXTURE_2D, src_tex);
		define_level(0, width, height, green);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);

		if (write == COPYIMAGE) {
			glCopyImageSubData(src_tex, GL_TEXTURE_2D, 0, 0, 0, 0,
					   tex, GL_TEXTURE_2D, 1, 0, 0, 0,
					   width, height, 1);
		} else {
			glGenFramebuffers(1, &fbo);
			glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
			glFramebufferTexture2D(GL_READ_FRAMEBUFFER,
					       GL_COLOR_ATTACHMENT0,
					       GL_TEXTURE_2D, src_tex, 0);
			glBindTexture(GL_TEXTURE_2D, tex);
			glCopyTexSubImage2D(GL_TEXTURE_2D, 1, 0, 0, 0, 0,
					    width, height);
			glBindFramebuffer(GL_READ_FRAMEBUFFER,
					  piglit_winsys_fbo);
			glDeleteFramebuffers(1, &fbo);
		}

		glDeleteTextures(1, &src_tex);
		break;
	}
}

static enum piglit_result
test_write(void *data)
{
	const struct test_case *test = data;
	int width, height;
	bool pass;
	GLuint tex;

	if (test->write == COPYIMAGE &&
	    !piglit_is_extension_supported("GL_ARB_copy_image"))
		return PIGLIT_SKIP;

	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

	switch (test->sequence) {
	case REDEFINE_SMALLER:
		width = height = 4;
		define_level(0, 8, 8, red);
		define_level(1, width, height, red);
		define_level(0, 7, 7, red);
		break;
	case REDEFINE_LARGER:
		width = height = 2;
		define_level(0, 4, 4, red);
		define_level(1, width, height, red);
		define_level(0, 32, 32, red);
		break;
	case DRAW_LEVEL_0:
		width = height = 3;
		define_level(0, 8, 8, red);
		define_level(1, width, height, red);
		draw_level(tex, 0, 8, 8);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 1000);
		break;
	default:
		assert(!"unexpected sequence");
		return PIGLIT_FAIL;
	}

	write_level_1(tex, test->write, width, height);

	draw_level(tex, 1, width, height);
	pass = piglit_probe_rect_rgba(0, 0, width, height, green);

	glDeleteTextures(1, &tex);

	if (!piglit_check_gl_error(GL_NO_ERROR))
		pass = false;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

void
piglit_init(int argc, char **argv)
{
	prog = piglit_build_simple_program(
		"#version 140\n"
		"in vec4 piglit_vertex;\n"
		"void main()\n"
		"{\n"
		"	gl_Position = piglit_vertex;\n"
		"}\n",
		"#version 140\n"
		"uniform sampler2D tex;\n"
		"out vec4 color;\n"
		"void main()\n"
		"{\n"
		"	color = texelFetch(tex, ivec2(gl_FragCoord.xy), 0);\n"
		"}\n");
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

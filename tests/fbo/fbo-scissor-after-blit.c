/*
 * Copyright © 2026 Yichao Yu
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * \file fbo-scissor-after-blit.c
 *
 * Check that glBlitFramebuffer() with the scissor test enabled doesn't change
 * the scissor used by later draws.
 *
 * Drivers that implement a blit by drawing have to replace the scissor and
 * put it back afterwards.  Mesa's freedreno driver put back a scissor that
 * was one pixel too small in both directions.  On recent Adreno GPUs only
 * some formats, such as GL_RGBA16F, are blitted by drawing.
 *
 * The window is filled with blue and the scissored area is drawn in red
 * before the blit and in green after it, with the same scissor.  Red pixels
 * at the edge mean that the scissor became smaller.
 */

#include "piglit-util-gl.h"

#define SIZE 64

struct blit_case {
	GLenum format;
	int samples;
	int src_size;
	bool flip;
};

static enum piglit_result
test_blit(void *data);

#define BLIT_CASE(name, ...) \
	{ name, name, test_blit, &(struct blit_case) { __VA_ARGS__ } }

static const struct piglit_subtest subtests[] = {
	BLIT_CASE("rgba8-copy", GL_RGBA8, 0, SIZE, false),
	BLIT_CASE("rgba8-scaled", GL_RGBA8, 0, SIZE / 2, false),
	BLIT_CASE("rgba8-flipped", GL_RGBA8, 0, SIZE, true),
	BLIT_CASE("rgba8-resolve", GL_RGBA8, 4, SIZE, false),
	BLIT_CASE("rgba16f-copy", GL_RGBA16F, 0, SIZE, false),
	BLIT_CASE("rgba16f-scaled", GL_RGBA16F, 0, SIZE / 2, false),
	BLIT_CASE("rgba16f-flipped", GL_RGBA16F, 0, SIZE, true),
	BLIT_CASE("rgba16f-resolve", GL_RGBA16F, 4, SIZE, false),
	{ NULL }
};

static struct piglit_gl_test_config *piglit_config;

PIGLIT_GL_TEST_CONFIG_BEGIN

	piglit_config = &config;
	config.subtests = subtests;
	config.supports_gl_compat_version = 20;
	config.window_visual = PIGLIT_GL_VISUAL_RGBA |
			       PIGLIT_GL_VISUAL_DOUBLE;
	config.khr_no_error_support = PIGLIT_NO_ERRORS;

PIGLIT_GL_TEST_CONFIG_END

static GLenum
create_fbo(GLuint *fbo, GLuint *rb, GLenum format, int samples)
{
	GLenum status;

	glGenRenderbuffers(1, rb);
	glBindRenderbuffer(GL_RENDERBUFFER, *rb);
	glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format,
					 SIZE, SIZE);

	glGenFramebuffers(1, fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				  GL_RENDERBUFFER, *rb);

	status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	if (status == GL_FRAMEBUFFER_COMPLETE)
		glClear(GL_COLOR_BUFFER_BIT);

	return status;
}

static bool
probe_scissored_area(int x, int y, int w, int h)
{
	static const float green[] = { 0, 1, 0, 1 };
	static const float blue[] = { 0, 0, 1, 1 };
	const int right = x + w, top = y + h;
	bool pass = true;

	pass = piglit_probe_rect_rgba(x, y, w, h, green) && pass;
	pass = piglit_probe_rect_rgba(0, 0, piglit_width, y, blue) && pass;
	pass = piglit_probe_rect_rgba(0, top, piglit_width,
				      piglit_height - top, blue) && pass;
	pass = piglit_probe_rect_rgba(0, y, x, h, blue) && pass;
	pass = piglit_probe_rect_rgba(right, y, piglit_width - right, h,
				      blue) && pass;

	return pass;
}

static enum piglit_result
test_blit(void *data)
{
	const struct blit_case *c = data;
	const int x = piglit_width / 8, y = piglit_height / 4;
	const int w = piglit_width / 2, h = piglit_height / 2;
	GLuint fbo[2] = { 0 }, rb[2] = { 0 };
	GLint max_samples;
	GLenum status;
	bool pass = true;

	if (c->format == GL_RGBA16F &&
	    !piglit_is_extension_supported("GL_ARB_texture_float")) {
		printf("GL_ARB_texture_float not supported\n");
		return PIGLIT_SKIP;
	}

	/* Not every driver supports the 4 samples required by GL 3.0. */
	glGetIntegerv(GL_MAX_SAMPLES, &max_samples);
	if (c->samples > max_samples) {
		printf("%d samples not supported\n", c->samples);
		return PIGLIT_SKIP;
	}

	glClearColor(0, 0, 1, 1);
	status = create_fbo(&fbo[0], &rb[0], c->format, c->samples);
	if (status == GL_FRAMEBUFFER_COMPLETE)
		status = create_fbo(&fbo[1], &rb[1], c->format, 0);
	if (status != GL_FRAMEBUFFER_COMPLETE) {
		printf("Framebuffer incomplete: %s\n",
		       piglit_get_gl_enum_name(status));
		glDeleteFramebuffers(2, fbo);
		glDeleteRenderbuffers(2, rb);
		/* Don't let an error from above fail the next subtest. */
		piglit_reset_gl_error();
		return status == GL_FRAMEBUFFER_UNSUPPORTED ?
		       PIGLIT_SKIP : PIGLIT_FAIL;
	}

	/* Draw the background with another scissor, so that the driver gets a
	 * new one below even if an earlier subtest left a wrong one behind.
	 */
	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);
	glEnable(GL_SCISSOR_TEST);
	glScissor(0, 0, piglit_width, piglit_height);
	glColor4f(0, 0, 1, 1);
	piglit_draw_rect(-1, -1, 2, 2);

	glScissor(x, y, w, h);
	glColor4f(1, 0, 0, 1);
	piglit_draw_rect(-1, -1, 2, 2);

	glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo[0]);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo[1]);
	glBlitFramebuffer(0, 0, c->src_size, c->src_size,
			  0, c->flip ? SIZE : 0, SIZE, c->flip ? 0 : SIZE,
			  GL_COLOR_BUFFER_BIT, GL_NEAREST);

	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);
	glColor4f(0, 1, 0, 1);
	piglit_draw_rect(-1, -1, 2, 2);
	glDisable(GL_SCISSOR_TEST);

	pass = probe_scissored_area(x, y, w, h) && pass;
	pass = piglit_check_gl_error(GL_NO_ERROR) && pass;

	glDeleteFramebuffers(2, fbo);
	glDeleteRenderbuffers(2, rb);

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

void
piglit_init(int argc, char **argv)
{
	piglit_require_extension("GL_ARB_framebuffer_object");
}

enum piglit_result
piglit_display(void)
{
	enum piglit_result result;

	result = piglit_run_selected_subtests(
		subtests, piglit_config->selected_subtests,
		piglit_config->num_selected_subtests, PIGLIT_SKIP);

	piglit_present_results();

	return result;
}

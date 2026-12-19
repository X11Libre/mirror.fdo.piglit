/*
 * Copyright © 2026 Intel Corporation
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice (including the next
 * paragraph) shall be included in all copies or substantial portions of the
 * Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

/**
 * \file primitive-restart-triangles-autostrip.c
 *
 * Regression test for Mesa iris driver autostrip state initialization and
 * polarity bug (Wa_14024997852) causing a GPU hang on Panther Lake (PTL).
 *
 * Converted from pixel-space reduction of xe-render-hang-simplified2.html.
 */

#include "piglit-util-gl.h"

#define TARGET_WIDTH 1362
#define TARGET_HEIGHT 629

PIGLIT_GL_TEST_CONFIG_BEGIN
	config.supports_gl_core_version = 33;
	config.supports_gl_compat_version = 33;
	config.window_width = TARGET_WIDTH;
	config.window_height = TARGET_HEIGHT;
	config.window_visual = PIGLIT_GL_VISUAL_RGBA | PIGLIT_GL_VISUAL_DOUBLE;
	config.khr_no_error_support = PIGLIT_NO_ERRORS;
PIGLIT_GL_TEST_CONFIG_END

/* Offsets from pixel (836, 308), in units of 1/256 pixel at 1362x629. */
static const GLshort positions[][2] = {
	{  0,   0},
	{104, 101},
	{167, 101},
	{127, 128},
	{ 82, 132},
	{137, 141},
	{206,  99},
	{186, 127},
	{156, 140},
	{133, 158},
	{141, 162},
	{ 76, 131},
	{ 79, 173},
	{ 65, 152},
};

static const uint16_t live_indices[] = {
	6, 7, 5, 7, 8, 5, 5, 8, 4, 8, 9, 4, 9, 13, 4,
	13, 12, 4, 12, 11, 4, 4, 11, 3, 11, 10, 3, 3, 10, 2,
	10, 9, 2, 9, 8, 2, 8, 7, 2, 7, 6, 2, 2, 6, 1,
	6, 5, 1, 5, 4, 1,
};

static const char *vs_source =
	"#version 330\n"
	"in highp vec2 p;\n"
	"void main() {\n"
	"	if (gl_VertexID == 0) {\n"
	"		gl_Position = vec4(-9999.0, -9999.0, -9999.0, 1.0);\n"
	"		return;\n"
	"	}\n"
	"	vec2 pixel = vec2(836.0, 308.0) + p / 256.0;\n"
	"	gl_Position = vec4(pixel * 2.0 / vec2(1362.0, 629.0) - 1.0, 0.0, 1.0);\n"
	"}\n";

static const char *fs_source =
	"#version 330\n"
	"precision highp float;\n"
	"out vec4 o;\n"
	"void main() {\n"
	"	discard;\n"
	"}\n";

static GLuint program;
static GLuint vao, vbo, ebo;
static GLuint fbo, color_rb, depth_rb;
static size_t index_count;

void
piglit_init(int argc, char **argv)
{
	piglit_require_extension("GL_ARB_ES3_compatibility");

	/* Preserve the 1009 padding triangles before the 17 live triangles. */
	size_t zero_index_count = 1009 * 3;
	index_count = zero_index_count + ARRAY_SIZE(live_indices);
	uint16_t *indices = calloc(index_count, sizeof(*indices));
	if (!indices)
		piglit_report_result(PIGLIT_FAIL);

	memcpy(indices + zero_index_count, live_indices, sizeof(live_indices));

	program = piglit_build_simple_program_unlinked(vs_source, fs_source);
	glBindAttribLocation(program, 0, "p");
	glLinkProgram(program);
	if (!piglit_link_check_status(program))
		piglit_report_result(PIGLIT_FAIL);
	glUseProgram(program);

	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);

	glGenBuffers(1, &vbo);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);

	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_SHORT, GL_FALSE, 0, NULL);

	glGenBuffers(1, &ebo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, index_count * sizeof(*indices),
		     indices, GL_STATIC_DRAW);
	free(indices);

	/*
	 * Create an explicit 1362x629 FBO with 24-bit depth buffer so the
	 * exact pixel geometry reproduces regardless of window manager or -fbo.
	 */
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);

	glGenRenderbuffers(1, &color_rb);
	glBindRenderbuffer(GL_RENDERBUFFER, color_rb);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8,
			      TARGET_WIDTH, TARGET_HEIGHT);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
				  GL_RENDERBUFFER, color_rb);

	glGenRenderbuffers(1, &depth_rb);
	glBindRenderbuffer(GL_RENDERBUFFER, depth_rb);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24,
			      TARGET_WIDTH, TARGET_HEIGHT);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
				  GL_RENDERBUFFER, depth_rb);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		piglit_report_result(PIGLIT_FAIL);

	glViewport(0, 0, TARGET_WIDTH, TARGET_HEIGHT);
	glEnable(GL_PRIMITIVE_RESTART_FIXED_INDEX);

	if (!piglit_check_gl_error(GL_NO_ERROR))
		piglit_report_result(PIGLIT_FAIL);
}

enum piglit_result
piglit_display(void)
{
	bool pass = true;
	static const float white[] = { 1.0f, 1.0f, 1.0f, 1.0f };

	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glViewport(0, 0, TARGET_WIDTH, TARGET_HEIGHT);

	/*
	 * Run enough iterations to reliably trigger the PTL GPU hang when
	 * AutoStrip is not disabled.
	 */
	for (int i = 0; i < 64; i++) {
		glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT);
		glDrawElements(GL_TRIANGLES, (GLsizei)index_count,
			       GL_UNSIGNED_SHORT, NULL);
		glFlush();
	}
	glFinish();

	/* Fragment shader discards all fragments, so framebuffer stays white. */
	pass &= piglit_probe_pixel_rgba(836, 308, white);
	pass &= piglit_check_gl_error(GL_NO_ERROR);

	/* Blit to default framebuffer so -auto without -fbo displays cleanly. */
	glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, piglit_winsys_fbo);
	glBlitFramebuffer(0, 0, TARGET_WIDTH, TARGET_HEIGHT,
			  0, 0, piglit_width, piglit_height,
			  GL_COLOR_BUFFER_BIT, GL_NEAREST);
	glBindFramebuffer(GL_FRAMEBUFFER, piglit_winsys_fbo);

	piglit_present_results();

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

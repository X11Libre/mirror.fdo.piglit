/*
 * Copyright (C) 2024 Intel Corporation.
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
 * @file attribs-push-pop.c
 *
 * Test glPushAttrib() and glPopAttrib().
 */

#include "piglit-util-gl.h"


static const struct piglit_subtest subtests[6];
static struct piglit_gl_test_config *piglit_config;

PIGLIT_GL_TEST_CONFIG_BEGIN
	piglit_config = &config;
	config.supports_gl_compat_version = 10;
	config.subtests = subtests;
	config.khr_no_error_support = PIGLIT_NO_ERRORS;
PIGLIT_GL_TEST_CONFIG_END


static bool
set_depth_range(GLdouble near, GLdouble far)
{
	glDepthRange(near, far);
	if (!piglit_check_gl_error(GL_NO_ERROR)) {
		fprintf(stderr, "Failed to set depth range\n");
		return false;
	}
	return true;
}

static bool
expect_depth_range(GLdouble expected_near, GLdouble expected_far)
{
	GLdouble vals[2];
	const GLdouble epsilon = 1e-5;

	glGetDoublev(GL_DEPTH_RANGE, vals);
	if (!piglit_check_gl_error(GL_NO_ERROR)) {
		fprintf(stderr, "Failed to get depth range\n");
		return false;
	}

	if (fabs(vals[0] - expected_near) > epsilon ||
	    fabs(vals[1] - expected_far) > epsilon) {
		fprintf(stderr, "Expected [%f, %f], got [%f, %f]\n",
			expected_near, expected_far, vals[0], vals[1]);
		return false;
	}
	return true;
}

static bool
expect_integer(GLenum pname, GLint expected)
{
	GLint val;

	glGetIntegerv(pname, &val);
	if (!piglit_check_gl_error(GL_NO_ERROR)) {
		fprintf(stderr, "Failed to get %s\n",
			piglit_get_gl_enum_name(pname));
		return false;
	}

	if (val != expected) {
		fprintf(stderr, "Expected %s = 0x%x, got 0x%x\n",
			piglit_get_gl_enum_name(pname), expected, val);
		return false;
	}
	return true;
}

static enum piglit_result
test_transform_bit_default_matrix_mode(void *data)
{
	bool pass = true;

	(void)data;

	/* Test GL_TRANSFORM_BIT before anything sets the matrix mode, which
	 * starts as GL_MODELVIEW. Popping it must restore GL_MODELVIEW, and
	 * glPushMatrix() must then push the modelview stack.
	 * Refs https://gitlab.freedesktop.org/mesa/mesa/-/work_items/17270
	 */
	pass = expect_integer(GL_MATRIX_MODE, GL_MODELVIEW) && pass;
	glPushAttrib(GL_TRANSFORM_BIT);
	glPopAttrib();
	pass = expect_integer(GL_MATRIX_MODE, GL_MODELVIEW) && pass;
	glPushMatrix();
	pass = expect_integer(GL_MODELVIEW_STACK_DEPTH, 2) && pass;
	glPopMatrix();
	pass = expect_integer(GL_MODELVIEW_STACK_DEPTH, 1) && pass;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

static enum piglit_result
test_depth_range_restore(void *data)
{
	bool pass = true;

	(void)data;

	if (!set_depth_range(0.1, 0.9) || !expect_depth_range(0.1, 0.9))
		return PIGLIT_FAIL;

	glPushAttrib(GL_VIEWPORT_BIT);
	pass = set_depth_range(0.2, 0.8) && pass;
	glPopAttrib();
	pass = expect_depth_range(0.1, 0.9) && pass;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

static enum piglit_result
test_depth_range_unrelated_mask(void *data)
{
	bool pass = true;

	(void)data;

	if (!set_depth_range(0.1, 0.9) || !expect_depth_range(0.1, 0.9))
		return PIGLIT_FAIL;

	glPushAttrib(GL_FOG_BIT);
	pass = set_depth_range(0.2, 0.8) && pass;
	glPopAttrib();
	pass = expect_depth_range(0.2, 0.8) && pass;

	/* Restore baseline for following subtests. */
	pass = set_depth_range(0.1, 0.9) && pass;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

static enum piglit_result
test_depth_range_nested_same_mask(void *data)
{
	bool pass = true;

	(void)data;

	if (!set_depth_range(0.1, 0.9) || !expect_depth_range(0.1, 0.9))
		return PIGLIT_FAIL;

	glPushAttrib(GL_VIEWPORT_BIT);
	pass = set_depth_range(0.3, 0.7) && pass;
	glPushAttrib(GL_VIEWPORT_BIT);
	pass = set_depth_range(0.4, 0.6) && pass;
	glPopAttrib();
	pass = expect_depth_range(0.3, 0.7) && pass;
	glPopAttrib();
	pass = expect_depth_range(0.1, 0.9) && pass;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

static enum piglit_result
test_depth_range_nested_different_mask(void *data)
{
	bool pass = true;

	(void)data;

	if (!set_depth_range(0.1, 0.9) || !expect_depth_range(0.1, 0.9))
		return PIGLIT_FAIL;

	/**
	 * The masks are different, and the value changed inside the
	 * "unrelated" scope should be restored by the first scope.
	 * Refs https://gitlab.freedesktop.org/mesa/mesa/-/issues/11417
	 */
	glPushAttrib(GL_VIEWPORT_BIT);
	glPushAttrib(GL_FOG_BIT);
	pass = set_depth_range(0.3, 0.7) && pass;
	glPopAttrib();
	pass = expect_depth_range(0.3, 0.7) && pass;
	glPopAttrib();
	pass = expect_depth_range(0.1, 0.9) && pass;

	return pass ? PIGLIT_PASS : PIGLIT_FAIL;
}

static const struct piglit_subtest subtests[6] = {
	{
		"transform-bit-default-matrix-mode",
		"transform-bit-default-matrix-mode",
		test_transform_bit_default_matrix_mode,
		NULL
	},
	{
		"depth-range-restore",
		"depth-range-restore",
		test_depth_range_restore,
		NULL
	},
	{
		"depth-range-unrelated-mask",
		"depth-range-unrelated-mask",
		test_depth_range_unrelated_mask,
		NULL
	},
	{
		"depth-range-nested-same-mask",
		"depth-range-nested-same-mask",
		test_depth_range_nested_same_mask,
		NULL
	},
	{
		"depth-range-nested-different-mask",
		"depth-range-nested-different-mask",
		test_depth_range_nested_different_mask,
		NULL
	},
	{ NULL }
};

enum piglit_result
piglit_display(void)
{
	/* never get here */
	return PIGLIT_FAIL;
}

void
piglit_init(int argc, char **argv)
{
	enum piglit_result result;

	(void)argc;
	(void)argv;

	result = piglit_run_selected_subtests(subtests,
					      piglit_config->selected_subtests,
					      piglit_config->num_selected_subtests,
					      PIGLIT_SKIP);
	piglit_report_result(result);
}

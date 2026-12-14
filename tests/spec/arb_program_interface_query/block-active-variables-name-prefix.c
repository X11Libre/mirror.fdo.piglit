/*
 * Copyright © 2026 Timothy Arceri
 * SPDX-License-Identifier: MIT
 */

/**
 * \file block-active-variables-name-prefix.c
 *
 * Tests that GL_ACTIVE_VARIABLES of a uniform block only lists the block's
 * members, when another stage declares a uniform with the block's name.
 *
 * The members of uniform N { float a[2][2]; } inst; are named "N.a[0][0]"
 * and "N.a[1][0]", which start with the name of the uniform N, followed by
 * a '.'. Mesa looked the members up by name and could return the uniform N
 * instead.
 *
 * From the GL_ARB_program_interface_query spec:
 *
 *    "ACTIVE_VARIABLES ... returns an array of active variable indices
 *    associated with an atomic counter buffer, active uniform block, or
 *    shader storage block."
 */

#include "piglit-util-gl.h"

PIGLIT_GL_TEST_CONFIG_BEGIN

	config.supports_gl_core_version = 43;
	config.khr_no_error_support = PIGLIT_NO_ERRORS;

PIGLIT_GL_TEST_CONFIG_END

static const char vs_source[] =
	"#version 430\n"
	"uniform float N;\n"
	"void main()\n"
	"{\n"
	"	gl_Position = vec4(N);\n"
	"}\n";

static const char fs_source[] =
	"#version 430\n"
	"uniform N {\n"
	"	float a[2][2];\n"
	"} inst;\n"
	"out vec4 color;\n"
	"void main()\n"
	"{\n"
	"	color = vec4(inst.a[0][0], inst.a[0][1],\n"
	"		     inst.a[1][0], inst.a[1][1]);\n"
	"}\n";

void
piglit_init(int argc, char **argv)
{
	bool pass = true;
	GLuint prog = piglit_build_simple_program(vs_source, fs_source);

	GLuint block = glGetProgramResourceIndex(prog, GL_UNIFORM_BLOCK, "N");
	if (block == GL_INVALID_INDEX) {
		printf("uniform block N not found\n");
		piglit_report_result(PIGLIT_FAIL);
	}

	const GLenum num_prop = GL_NUM_ACTIVE_VARIABLES;
	GLint num_vars = 0;
	glGetProgramResourceiv(prog, GL_UNIFORM_BLOCK, block, 1, &num_prop, 1,
			       NULL, &num_vars);
	if (num_vars != 2) {
		printf("GL_NUM_ACTIVE_VARIABLES: expected 2, got %d\n",
		       num_vars);
		pass = false;
	}

	GLint vars[16];
	GLsizei count = 0;
	const GLenum vars_prop = GL_ACTIVE_VARIABLES;
	glGetProgramResourceiv(prog, GL_UNIFORM_BLOCK, block, 1, &vars_prop,
			       ARRAY_SIZE(vars), &count, vars);

	for (GLsizei i = 0; i < count; i++) {
		char name[64];
		glGetProgramResourceName(prog, GL_UNIFORM, vars[i],
					 sizeof(name), NULL, name);

		const GLenum block_prop = GL_BLOCK_INDEX;
		GLint var_block = -1;
		glGetProgramResourceiv(prog, GL_UNIFORM, vars[i], 1,
				       &block_prop, 1, NULL, &var_block);

		if (strncmp(name, "N.a[", 4) != 0 ||
		    var_block != (GLint) block) {
			printf("GL_ACTIVE_VARIABLES[%d] is uniform %s in block "
			       "%d, expected a member of block N (%u)\n",
			       i, name, var_block, block);
			pass = false;
		}
	}

	pass = piglit_check_gl_error(GL_NO_ERROR) && pass;

	piglit_report_result(pass ? PIGLIT_PASS : PIGLIT_FAIL);
}

enum piglit_result
piglit_display(void)
{
	/* UNREACHED */
	return PIGLIT_FAIL;
}

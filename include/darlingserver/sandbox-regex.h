/**
 * This file is part of Darling.
 *
 * Copyright (C) 2026 Darling Developers
 *
 * Darling is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Darling is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Darling.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _DARLINGSERVER_SANDBOX_REGEX_H_
#define _DARLINGSERVER_SANDBOX_REGEX_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * The regular expressions of sandbox profiles: . * + ? | () [] ^ $ and \ before a
 * character that then stands for itself. An expression matches anywhere in the text unless
 * it is anchored. Published profiles use no other construct. A '{' that is not escaped, and
 * a \ before a letter or a digit, mean different things in different dialects, so both are
 * errors rather than guesses.
 *
 * Matching takes time proportional to the text times the expression, whatever they are: the
 * text comes from the process that is being held back.
 */

typedef struct sandbox_regex sandbox_regex_t;

#ifdef __cplusplus
extern "C" {
#endif

/* ignore_case is about the letters of ASCII. NULL with *error set to a constant string if the expression is not valid */
sandbox_regex_t* sandbox_regex_compile(const char* text, bool ignore_case, const char** error);
bool sandbox_regex_match(const sandbox_regex_t* regex, const char* text, size_t length);
void sandbox_regex_free(sandbox_regex_t* regex);

#ifdef __cplusplus
}
#endif

#endif /* _DARLINGSERVER_SANDBOX_REGEX_H_ */

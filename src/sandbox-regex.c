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

#include <darlingserver/sandbox-regex.h>

#include <stdlib.h>
#include <string.h>

/* A Thompson automaton: "split" has two successors, the anchors consume nothing */
enum { op_set, op_split, op_begin, op_end, op_accept };

struct state {
	uint8_t op;
	int out;
	int out2;
	int set;
};

struct sandbox_regex {
	struct state* states;
	int state_count;
	int state_capacity;
	uint8_t (*sets)[32];
	int set_count;
	int set_capacity;
	int start;
};

/* A part of the automaton with one way in and one way out: the state `last`, a split whose
 * `out` is not set yet */
struct part {
	int first;
	int last;
};

struct parser {
	sandbox_regex_t* regex;
	const char* p;
	const char* error;
	int depth;
	bool ignore_case;
};

#define MAX_STATES 65536
#define MAX_NESTING 200

static int add_state(struct parser* s, int op)
{
	sandbox_regex_t* r = s->regex;
	if (r->state_count == r->state_capacity) {
		int capacity = r->state_capacity ? r->state_capacity * 2 : 64;
		struct state* states = capacity <= MAX_STATES ? realloc(r->states, capacity * sizeof(*states)) : NULL;
		if (!states) {
			s->error = "regular expression too large";
			return -1;
		}
		r->states = states;
		r->state_capacity = capacity;
	}
	r->states[r->state_count] = (struct state){ .op = op, .out = -1, .out2 = -1, .set = -1 };
	return r->state_count++;
}

static uint8_t* add_set(struct parser* s, int state)
{
	sandbox_regex_t* r = s->regex;
	if (r->set_count == r->set_capacity) {
		int capacity = r->set_capacity ? r->set_capacity * 2 : 64;
		uint8_t(*sets)[32] = realloc(r->sets, capacity * sizeof(*sets));
		if (!sets) {
			s->error = "out of memory";
			return NULL;
		}
		r->sets = sets;
		r->set_capacity = capacity;
	}
	memset(r->sets[r->set_count], 0, 32);
	r->states[state].set = r->set_count;
	return r->sets[r->set_count++];
}

static void set_add(uint8_t* set, unsigned char c)
{
	set[c >> 3] |= 1 << (c & 7);
}

static bool is_alphanumeric(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

static void set_add_other_case(uint8_t* set)
{
	for (int c = 'a'; c <= 'z'; c++) {
		const int upper = c - 'a' + 'A';
		if (set[c >> 3] & 1 << (c & 7))
			set_add(set, upper);
		else if (set[upper >> 3] & 1 << (upper & 7))
			set_add(set, c);
	}
}

static struct part parse_alternatives(struct parser* s);

/* [..]: ranges, a leading ^ and a leading ] as in POSIX; \ quotes the next character, which
 * the expressions published for sandbox-exec rely on */
static void parse_set(struct parser* s, uint8_t* set)
{
	bool negate = false, first = true;

	if (*s->p == '^') {
		negate = true;
		s->p++;
	}
	for (;; first = false) {
		unsigned char low = *s->p++;
		if (low == '\0') {
			s->p--;
			s->error = "missing ] in regular expression";
			return;
		}
		if (low == ']' && !first)
			break;
		if (low == '[' && (*s->p == ':' || *s->p == '.' || *s->p == '=')) {
			s->error = "character classes are not supported in regular expressions";
			return;
		}
		if (low == '\\') {
			if (*s->p == '\0' || is_alphanumeric(*s->p)) {
				s->error = "unknown escape in regular expression";
				return;
			}
			low = *s->p++;
		}
		unsigned char high = low;
		if (s->p[0] == '-' && s->p[1] != ']' && s->p[1] != '\0') {
			s->p++;
			high = *s->p++;
			if (high == '\\') {
				if (*s->p == '\0' || is_alphanumeric(*s->p)) {
					s->error = "unknown escape in regular expression";
					return;
				}
				high = *s->p++;
			}
			if (high < low) {
				s->error = "bad range in regular expression";
				return;
			}
		}
		for (int c = low; c <= high; c++)
			set_add(set, c);
	}
	if (s->ignore_case)
		set_add_other_case(set);
	if (negate) {
		for (int i = 0; i < 32; i++)
			set[i] = ~set[i];
	}
}

static struct part parse_atom(struct parser* s)
{
	struct part part = { -1, -1 };
	char c = *s->p++;

	if (c == '(') {
		if (++s->depth > MAX_NESTING) {
			s->error = "regular expression nested too deeply";
			return part;
		}
		part = parse_alternatives(s);
		s->depth--;
		if (!s->error && *s->p++ != ')') {
			s->p--;
			s->error = "missing ) in regular expression";
		}
		return part;
	}

	int state = add_state(s, c == '^' ? op_begin : c == '$' ? op_end : op_set);
	int last = add_state(s, op_split);
	if (state < 0 || last < 0)
		return part;
	s->regex->states[state].out = last;
	part.first = state;
	part.last = last;
	if (c == '^' || c == '$')
		return part;

	uint8_t* set = add_set(s, state);
	if (!set)
		return part;
	switch (c) {
		case '.':
			memset(set, 0xff, 32);
			break;
		case '[':
			parse_set(s, set);
			break;
		case '*':
		case '+':
		case '?':
			s->error = "nothing to repeat in regular expression";
			break;
		case '{':
			s->error = "{ is not supported in regular expressions; write \\{ for the character";
			break;
		case '\\':
			if (*s->p == '\0' || is_alphanumeric(*s->p)) {
				s->error = "unknown escape in regular expression";
				break;
			}
			set_add(set, *s->p++);
			break;
		default:
			set_add(set, c);
			break;
	}
	if (s->ignore_case && c != '[')
		set_add_other_case(set);
	return part;
}

static struct part parse_sequence(struct parser* s)
{
	int empty = add_state(s, op_split);
	struct part whole = { empty, empty };

	while (!s->error && *s->p != '\0' && *s->p != '|' && *s->p != ')') {
		struct part part = parse_atom(s);
		while (!s->error && (*s->p == '*' || *s->p == '+' || *s->p == '?')) {
			char repeat = *s->p++;
			int split = add_state(s, op_split);
			int last = add_state(s, op_split);
			if (split < 0 || last < 0)
				break;
			struct state* states = s->regex->states;
			states[split].out = part.first;
			states[split].out2 = last;
			states[part.last].out = repeat == '?' ? last : split;
			part.first = repeat == '+' ? part.first : split;
			part.last = last;
		}
		if (s->error)
			break;
		s->regex->states[whole.last].out = part.first;
		whole.last = part.last;
	}
	return whole;
}

static struct part parse_alternatives(struct parser* s)
{
	struct part whole = parse_sequence(s);

	while (!s->error && *s->p == '|') {
		s->p++;
		struct part other = parse_sequence(s);
		int split = add_state(s, op_split);
		int last = add_state(s, op_split);
		if (s->error)
			break;
		struct state* states = s->regex->states;
		states[split].out = whole.first;
		states[split].out2 = other.first;
		states[whole.last].out = last;
		states[other.last].out = last;
		whole.first = split;
		whole.last = last;
	}
	return whole;
}

sandbox_regex_t* sandbox_regex_compile(const char* text, bool ignore_case, const char** error)
{
	struct parser s = { .regex = calloc(1, sizeof(sandbox_regex_t)), .p = text, .ignore_case = ignore_case };
	if (!s.regex) {
		*error = "out of memory";
		return NULL;
	}

	struct part whole = parse_alternatives(&s);
	if (!s.error && *s.p != '\0')
		s.error = "unexpected ) in regular expression";
	int accept = s.error ? -1 : add_state(&s, op_accept);
	if (s.error) {
		*error = s.error;
		sandbox_regex_free(s.regex);
		return NULL;
	}
	s.regex->states[whole.last].out = accept;
	s.regex->start = whole.first;
	return s.regex;
}

void sandbox_regex_free(sandbox_regex_t* regex)
{
	if (!regex)
		return;
	free(regex->states);
	free(regex->sets);
	free(regex);
}

/* Adds the states that can be reached from `state` without consuming anything; true if one
 * of them accepts */
static bool reach(const sandbox_regex_t* r, int state, bool at_begin, bool at_end, int* list, int* count, uint32_t* seen, uint32_t mark, int* stack)
{
	int depth = 0;
	stack[depth++] = state;
	while (depth > 0) {
		int i = stack[--depth];
		if (i < 0 || seen[i] == mark)
			continue;
		seen[i] = mark;
		const struct state* st = &r->states[i];
		switch (st->op) {
			case op_accept:
				return true;
			case op_set:
				list[(*count)++] = i;
				break;
			case op_begin:
				if (at_begin)
					stack[depth++] = st->out;
				break;
			case op_end:
				if (at_end)
					stack[depth++] = st->out;
				break;
			case op_split:
				stack[depth++] = st->out;
				stack[depth++] = st->out2;
				break;
		}
	}
	return false;
}

bool sandbox_regex_match(const sandbox_regex_t* r, const char* text, size_t length)
{
	const size_t n = r->state_count;
	/* the stack holds at most two entries for each state */
	int* memory = malloc((n * 4 + 4) * sizeof(int) + n * sizeof(uint32_t));
	if (!memory)
		abort(); /* no answer would be a safe one: a deny rule must not stop matching */
	int* current = memory;
	int* next = memory + n;
	int* stack = memory + 2 * n;
	uint32_t* seen = (uint32_t*)(memory + 4 * n + 4);
	memset(seen, 0, n * sizeof(uint32_t));

	bool matched = false;
	int count = 0;
	for (size_t i = 0;; i++) {
		/* a match may start at every position */
		if (reach(r, r->start, i == 0, i == length, current, &count, seen, (uint32_t)i + 1, stack)) {
			matched = true;
			break;
		}
		if (i == length)
			break;
		const unsigned char c = text[i];
		int next_count = 0;
		for (int k = 0; k < count && !matched; k++) {
			const struct state* st = &r->states[current[k]];
			if (r->sets[st->set][c >> 3] & (1 << (c & 7)))
				matched = reach(r, st->out, false, i + 1 == length, next, &next_count, seen, (uint32_t)i + 2, stack);
		}
		if (matched)
			break;
		int* swap = current;
		current = next;
		next = swap;
		count = next_count;
	}
	free(memory);
	return matched;
}

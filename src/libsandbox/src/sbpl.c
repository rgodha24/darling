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

#include "sbpl.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <darlingserver/sandbox-profile.h>
#include <darlingserver/sandbox-regex.h>

/*
 * What is known about the language comes from public material: sandbox-exec(1), sandbox(7), the
 * profiles in the sources of Chromium, WebKit, OpenAI Codex, Bazel and Nix, and Blazakis, "The
 * Apple Sandbox" (Black Hat DC 2011), which describes the interpreter as a TinyScheme.
 *
 * A name that is not implemented is an error, never ignored: a profile that means more than it
 * can enforce must not be applied.
 */

enum type {
	t_nil,
	t_boolean,
	t_number,
	t_string,
	t_symbol,
	t_pair,
	t_closure,
	t_builtin,
	t_special,
	t_operation,
	t_filter,
	t_modifier,
	t_unspecified,
};

struct interpreter;
struct value;
struct frame;

typedef struct value* (*builtin_t)(struct interpreter* in, struct value* arguments, const void* data);
typedef struct value* (*special_t)(struct interpreter* in, struct value* form, struct frame* env);

struct filter {
	uint8_t type;
	uint8_t key;
	uint8_t match;
	uint32_t number_low;
	uint32_t number_high;
	const char* string;
	struct filter* children;
	struct filter* next;
};

struct value {
	enum type type;
	int line;
	union {
		int64_t number;
		const char* string;
		struct {
			struct value* head;
			struct value* tail;
		};
		struct {
			struct value* parameters;
			struct value* body;
			struct frame* env;
		};
		struct {
			builtin_t function;
			const void* data;
		};
		special_t special;
		struct filter* filter;
		struct {
			int signal; /* a modifier: the signal to send, or 0 */
			int unconfined; /* the modifier no-sandbox */
		};
	};
};

struct binding {
	struct binding* next;
	const char* name;
	struct value* value;
};

struct frame {
	struct frame* parent;
	struct binding* bindings;
};

struct rule {
	const char* operation;
	uint8_t action;
	uint8_t signal;
	struct filter* filter;
};

struct block {
	struct block* next;
	max_align_t data[];
};

struct interpreter {
	jmp_buf failed;
	char message[1024];
	struct block* blocks;
	size_t allocated;
	const struct sbpl_parameter* parameters;
	const char* file;
	int line;
	int depth;
	int import_depth;
	uint64_t steps;
	struct frame* globals;
	struct filter* context; /* of the enclosing with-filter forms */
	bool versioned;
	struct rule* rules;
	size_t rule_count;
	size_t rule_capacity;
};

#define MAX_DEPTH 1000
#define MAX_STEPS 20000000
#define MAX_MEMORY (256u << 20)

static struct value nil = { .type = t_nil };
static struct value truth = { .type = t_boolean, .number = 1 };
static struct value falsehood = { .type = t_boolean, .number = 0 };
static struct value unspecified = { .type = t_unspecified };

__attribute__((noreturn, format(printf, 2, 3)))
static void fail(struct interpreter* in, const char* format, ...)
{
	char text[768];
	va_list list;
	va_start(list, format);
	vsnprintf(text, sizeof(text), format, list);
	va_end(list);
	snprintf(in->message, sizeof(in->message), "%s:%d: %s", in->file, in->line, text);
	longjmp(in->failed, 1);
}

static void* allocate(struct interpreter* in, size_t size)
{
	in->allocated += size + sizeof(struct block);
	struct block* block = in->allocated <= MAX_MEMORY ? calloc(1, sizeof(*block) + size) : NULL;
	if (!block)
		fail(in, "out of memory");
	block->next = in->blocks;
	in->blocks = block;
	return block->data;
}

static struct value* make(struct interpreter* in, enum type type)
{
	struct value* v = allocate(in, sizeof(*v));
	v->type = type;
	v->line = in->line;
	return v;
}

static struct value* make_number(struct interpreter* in, int64_t number)
{
	struct value* v = make(in, t_number);
	v->number = number;
	return v;
}

static struct value* make_string(struct interpreter* in, enum type type, const char* text, size_t length)
{
	char* copy = allocate(in, length + 1);
	memcpy(copy, text, length);
	struct value* v = make(in, type);
	v->string = copy;
	return v;
}

static struct value* cons(struct interpreter* in, struct value* head, struct value* tail)
{
	struct value* v = make(in, t_pair);
	v->head = head;
	v->tail = tail;
	return v;
}

static struct value* boolean(bool value)
{
	return value ? &truth : &falsehood;
}

static bool is_true(const struct value* v)
{
	return !(v->type == t_boolean && v->number == 0);
}

static bool is_symbol(const struct value* v, const char* name)
{
	return v->type == t_symbol && strcmp(v->string, name) == 0;
}

/* Reader */

struct reader {
	struct interpreter* in;
	const char* p;
};

static void skip_space(struct reader* r)
{
	for (;; r->p++) {
		if (*r->p == ';') {
			while (*r->p != '\0' && *r->p != '\n')
				r->p++;
		}
		if (*r->p == '#' && r->p[1] == '|') {
			r->p += 2;
			while (*r->p != '\0' && !(r->p[0] == '|' && r->p[1] == '#')) {
				if (*r->p == '\n')
					r->in->line++;
				r->p++;
			}
			if (*r->p == '\0')
				fail(r->in, "comment is not closed");
			r->p++;
			continue;
		}
		if (*r->p == '\n')
			r->in->line++;
		else if (*r->p != ' ' && *r->p != '\t' && *r->p != '\r' && *r->p != '\f')
			return;
	}
}

static int hex_digit(char c)
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* "..." has the usual escapes. In #"...", the form for regular expressions, a backslash stands
 * for itself, except before a quotation mark. */
static struct value* read_string(struct reader* r, bool raw)
{
	size_t length = strlen(r->p), used = 0;
	char* text = allocate(r->in, length + 1);
	const int line = r->in->line;

	for (;;) {
		char c = *r->p++;
		if (c == '\0') {
			r->in->line = line;
			fail(r->in, "string is not closed");
		}
		if (c == '"')
			break;
		if (c == '\n')
			r->in->line++;
		if (c == '\\' && *r->p != '\0') {
			if (raw) {
				if (*r->p == '"')
					c = *r->p++;
				else if (*r->p == '\\') {
					text[used++] = c;
					r->p++;
				}
			} else {
				c = *r->p++;
				if (c == 'n')
					c = '\n';
				else if (c == 't')
					c = '\t';
				else if (c == 'r')
					c = '\r';
				else if (c == 'x' && hex_digit(r->p[0]) >= 0 && hex_digit(r->p[1]) >= 0) {
					c = hex_digit(r->p[0]) * 16 + hex_digit(r->p[1]);
					r->p += 2;
					if (c == '\0')
						fail(r->in, "NUL in a string");
				}
			}
		}
		text[used++] = c;
	}
	return make_string(r->in, t_string, text, used);
}

static bool ends_token(char c)
{
	return c == '\0' || strchr(" \t\r\n\f()\";'", c) != NULL;
}

static struct value* read_form(struct reader* r)
{
	struct interpreter* in = r->in;
	skip_space(r);
	const int line = in->line;

	if (*r->p == '\0')
		fail(in, "unexpected end of the profile");
	if (*r->p == ')')
		fail(in, "unexpected )");
	if (*r->p == '\'') {
		r->p++;
		struct value* quoted = cons(in, read_form(r), &nil);
		return cons(in, make_string(in, t_symbol, "quote", 5), quoted);
	}
	if (*r->p == '"') {
		r->p++;
		return read_string(r, false);
	}
	if (r->p[0] == '#' && r->p[1] == '"') {
		r->p += 2;
		return read_string(r, true);
	}
	if (*r->p == '`' || *r->p == ',')
		fail(in, "quasiquotation is not supported");
	if (*r->p == '(') {
		r->p++;
		if (++in->depth > MAX_DEPTH)
			fail(in, "nested too deeply");
		struct value* first = &nil;
		struct value** last = &first;
		for (;;) {
			skip_space(r);
			if (*r->p == '\0') {
				in->line = line;
				fail(in, "list is not closed");
			}
			if (*r->p == ')') {
				r->p++;
				break;
			}
			if (r->p[0] == '.' && ends_token(r->p[1]) && first->type == t_pair) {
				r->p++;
				*last = read_form(r);
				skip_space(r);
				if (*r->p++ != ')')
					fail(in, "expected ) after the end of a dotted list");
				break;
			}
			struct value* pair = cons(in, read_form(r), &nil);
			pair->line = in->line;
			*last = pair;
			last = &pair->tail;
		}
		in->depth--;
		if (first->type == t_pair)
			first->line = line;
		return first;
	}

	const char* start = r->p;
	while (!ends_token(*r->p))
		r->p++;
	size_t length = r->p - start;
	char token[256];
	if (length >= sizeof(token))
		fail(in, "name is too long");
	memcpy(token, start, length);
	token[length] = '\0';

	if (strcmp(token, "#t") == 0)
		return &truth;
	if (strcmp(token, "#f") == 0)
		return &falsehood;
	const char* digits = token;
	int base = 10;
	if (token[0] == '#') {
		base = token[1] == 'o' ? 8 : token[1] == 'x' ? 16 : token[1] == 'b' ? 2 : token[1] == 'd' ? 10 : 0;
		if (base == 0)
			fail(in, "unknown syntax: %s", token);
		digits += 2;
	}
	char* end;
	errno = 0;
	long long number = strtoll(digits, &end, base);
	if (end != digits && *end == '\0') {
		if (errno == ERANGE)
			fail(in, "number is too large: %s", token);
		return make_number(in, number);
	}
	if (token[0] == '#')
		fail(in, "unknown syntax: %s", token);
	return make_string(in, t_symbol, token, length);
}

/* Evaluator */

static struct value* evaluate(struct interpreter* in, struct value* form, struct frame* env);

static struct binding* find_binding(struct frame* env, const char* name)
{
	for (; env; env = env->parent) {
		for (struct binding* b = env->bindings; b; b = b->next) {
			if (strcmp(b->name, name) == 0)
				return b;
		}
	}
	return NULL;
}

static void define(struct interpreter* in, struct frame* env, const char* name, struct value* value)
{
	for (struct binding* b = env->bindings; b; b = b->next) {
		if (strcmp(b->name, name) == 0) {
			b->value = value;
			return;
		}
	}
	struct binding* b = allocate(in, sizeof(*b));
	b->name = name;
	b->value = value;
	b->next = env->bindings;
	env->bindings = b;
}

static const struct {
	const char* name;
	uint8_t flags;
} operations[] = {
#define OPERATION(name, flags) { name, flags },
	DSERVER_SANDBOX_OPERATIONS(OPERATION)
#undef OPERATION
};

#define OPERATION_COUNT (sizeof(operations) / sizeof(operations[0]))

/* An operation that is the name of a group: published profiles allow them without the '*' and
 * the whole group works then (OpenAI Codex: a shell script runs with process-exec alone) */
static const char* const groups[] = { "process-exec", "ipc-posix-sem", "ipc-posix-shm", "iokit-open" };

static bool operation_matches(const char* pattern, const char* name)
{
	size_t length = strlen(pattern);
	return pattern[length - 1] == '*' ? strncmp(pattern, name, length - 1) == 0 : strcmp(pattern, name) == 0;
}

static const char* find_operation(struct interpreter* in, const char* name)
{
	size_t length = strlen(name);
	if (length == 0)
		return NULL;
	if (strcmp(name, "default") == 0)
		return name;
	for (size_t i = 0; i < sizeof(groups) / sizeof(groups[0]); i++) {
		if (strcmp(groups[i], name) == 0) {
			char* pattern = allocate(in, length + 2);
			memcpy(pattern, name, length);
			pattern[length] = '*';
			return pattern;
		}
	}
	for (size_t i = 0; i < OPERATION_COUNT; i++) {
		if (operation_matches(name, operations[i].name))
			return name;
	}
	return NULL;
}

static const struct {
	const char* name;
	int64_t value;
} constants[] = {
	{ "REGULAR-FILE", dserver_sandbox_vnode_regular },
	{ "DIRECTORY", dserver_sandbox_vnode_directory },
	{ "BLOCK-DEVICE", dserver_sandbox_vnode_block_device },
	{ "CHARACTER-DEVICE", dserver_sandbox_vnode_character_device },
	{ "SYMLINK", dserver_sandbox_vnode_symlink },
	{ "SOCKET", dserver_sandbox_vnode_socket },
	{ "FIFO", dserver_sandbox_vnode_fifo },
	{ "TTY", dserver_sandbox_vnode_tty },
	{ "self", dserver_sandbox_target_self },
	{ "same-sandbox", dserver_sandbox_target_same_sandbox },
	{ "others", dserver_sandbox_target_others },
	{ "children", dserver_sandbox_target_children },
	/* <sys/socket.h>, <sys/ttycom.h>, <sys/fsctl.h> and <sys/signal.h> of Darwin */
	{ "AF_UNIX", 1 },
	{ "AF_LOCAL", 1 },
	{ "AF_INET", 2 },
	{ "AF_ROUTE", 17 },
	{ "AF_INET6", 30 },
	{ "AF_SYSTEM", 32 },
	{ "SOCK_STREAM", 1 },
	{ "SOCK_DGRAM", 2 },
	{ "SOCK_RAW", 3 },
	{ "TIOCSTI", 0x80017472 },
	{ "TIOCGWINSZ", 0x40087468 },
	{ "TIOCGETA", 0x40487413 },
	{ "TIOCSETA", 0x80487414 },
	{ "TIOCSETAW", 0x80487415 },
	{ "TIOCSETAF", 0x80487416 },
	{ "FSIOC_CAS_BSDFLAGS", 0xc0184134 },
	{ "SIGKILL", 9 },
	{ "SIGTERM", 15 },
	{ "SIGUSR1", 30 },
	{ "SIGUSR2", 31 },
};

static const struct {
	const char* name;
	uint8_t protocol;
} protocols[] = {
	{ "ip", dserver_sandbox_ip },
	{ "ip4", dserver_sandbox_ip | dserver_sandbox_ip4 },
	{ "ip6", dserver_sandbox_ip | dserver_sandbox_ip6 },
	{ "tcp", dserver_sandbox_tcp },
	{ "tcp4", dserver_sandbox_tcp | dserver_sandbox_ip4 },
	{ "tcp6", dserver_sandbox_tcp | dserver_sandbox_ip6 },
	{ "udp", dserver_sandbox_udp },
	{ "udp4", dserver_sandbox_udp | dserver_sandbox_ip4 },
	{ "udp6", dserver_sandbox_udp | dserver_sandbox_ip6 },
	{ "unix", dserver_sandbox_unix },
	{ "unix-socket", dserver_sandbox_unix },
};

/* What a rule may say after "with". The ones that are only about logging change nothing:
 * nothing is logged here. */
static const char* const report_modifiers[] = {
	"report", "no-report", "log", "no-log", "telemetry", "no-telemetry", "telemetry-backtrace",
	"partial-symbolication", "no-callout", "message",
};

static struct value* look_up(struct interpreter* in, const char* name, struct frame* env)
{
	struct binding* b = find_binding(env, name);
	if (b)
		return b->value;
	const char* operation = find_operation(in, name);
	if (operation) {
		struct value* v = make(in, t_operation);
		v->string = operation;
		return v;
	}
	for (size_t i = 0; i < sizeof(constants) / sizeof(constants[0]); i++) {
		if (strcmp(constants[i].name, name) == 0)
			return make_number(in, constants[i].value);
	}
	for (size_t i = 0; i < sizeof(protocols) / sizeof(protocols[0]); i++) {
		if (strcmp(protocols[i].name, name) == 0)
			return make_string(in, t_symbol, name, strlen(name));
	}
	return NULL;
}

static struct value* evaluate_body(struct interpreter* in, struct value* body, struct frame* env)
{
	struct value* result = &unspecified;
	for (; body->type == t_pair; body = body->tail)
		result = evaluate(in, body->head, env);
	return result;
}

static struct value* apply(struct interpreter* in, struct value* function, struct value* arguments)
{
	if (function->type == t_builtin)
		return function->function(in, arguments, function->data);
	if (function->type != t_closure)
		fail(in, "not a function");

	struct frame* env = allocate(in, sizeof(*env));
	env->parent = function->env;
	struct value* parameter = function->parameters;
	for (; parameter->type == t_pair; parameter = parameter->tail, arguments = arguments->tail) {
		if (arguments->type != t_pair)
			fail(in, "too few arguments");
		if (parameter->head->type != t_symbol)
			fail(in, "a parameter must be a name");
		define(in, env, parameter->head->string, arguments->head);
	}
	if (parameter->type == t_symbol)
		define(in, env, parameter->string, arguments);
	else if (arguments->type == t_pair)
		fail(in, "too many arguments");
	return evaluate_body(in, function->body, env);
}

static struct value* evaluate(struct interpreter* in, struct value* form, struct frame* env)
{
	if (++in->steps > MAX_STEPS)
		fail(in, "the profile does not end");
	if (form->type == t_symbol) {
		struct value* v = look_up(in, form->string, env);
		if (!v)
			fail(in, "unbound variable: %s", form->string);
		return v;
	}
	if (form->type != t_pair)
		return form;

	if (form->line)
		in->line = form->line;
	const int line = in->line;
	if (++in->depth > MAX_DEPTH)
		fail(in, "nested too deeply");

	struct value* result;
	struct value* function = evaluate(in, form->head, env);
	if (function->type == t_special) {
		result = function->special(in, form->tail, env);
	} else {
		struct value* arguments = &nil;
		struct value** last = &arguments;
		for (struct value* a = form->tail; a->type == t_pair; a = a->tail) {
			*last = cons(in, evaluate(in, a->head, env), &nil);
			last = &(*last)->tail;
		}
		in->line = line;
		if (function->type != t_builtin && function->type != t_closure) {
			if (form->head->type == t_symbol)
				fail(in, "%s is not a function", form->head->string);
			fail(in, "not a function");
		}
		result = apply(in, function, arguments);
	}
	in->line = line;
	in->depth--;
	return result;
}

/* Special forms */

static struct value* need(struct interpreter* in, struct value** list, const char* what)
{
	if ((*list)->type != t_pair)
		fail(in, "expected %s", what);
	struct value* v = (*list)->head;
	*list = (*list)->tail;
	return v;
}

static struct value* special_quote(struct interpreter* in, struct value* form, struct frame* env)
{
	(void)env;
	return need(in, &form, "a value");
}

static struct value* make_closure(struct interpreter* in, struct value* parameters, struct value* body, struct frame* env)
{
	struct value* v = make(in, t_closure);
	v->parameters = parameters;
	v->body = body;
	v->env = env;
	return v;
}

static struct value* special_define(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* target = need(in, &form, "a name");
	if (target->type == t_pair) {
		if (target->head->type != t_symbol)
			fail(in, "expected a name");
		define(in, env, target->head->string, make_closure(in, target->tail, form, env));
	} else {
		if (target->type != t_symbol)
			fail(in, "expected a name");
		define(in, env, target->string, evaluate(in, need(in, &form, "a value"), env));
	}
	return &unspecified;
}

static struct value* special_define_once(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* target = form->type == t_pair ? form->head : &nil;
	const struct value* name = target->type == t_pair ? target->head : target;
	if (name->type == t_symbol && find_binding(env, name->string))
		return &unspecified;
	return special_define(in, form, env);
}

static struct value* special_set(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* name = need(in, &form, "a name");
	struct binding* b = name->type == t_symbol ? find_binding(env, name->string) : NULL;
	if (!b)
		fail(in, "set! of a name that is not defined");
	b->value = evaluate(in, need(in, &form, "a value"), env);
	return &unspecified;
}

static struct value* special_lambda(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* parameters = need(in, &form, "parameters");
	return make_closure(in, parameters, form, env);
}

static struct value* special_begin(struct interpreter* in, struct value* form, struct frame* env)
{
	return evaluate_body(in, form, env);
}

static struct value* special_if(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* condition = evaluate(in, need(in, &form, "a condition"), env);
	struct value* yes = need(in, &form, "a value");
	if (is_true(condition))
		return evaluate(in, yes, env);
	return form->type == t_pair ? evaluate(in, form->head, env) : &unspecified;
}

static struct value* special_when(struct interpreter* in, struct value* form, struct frame* env)
{
	return is_true(evaluate(in, need(in, &form, "a condition"), env)) ? evaluate_body(in, form, env) : &unspecified;
}

static struct value* special_unless(struct interpreter* in, struct value* form, struct frame* env)
{
	return is_true(evaluate(in, need(in, &form, "a condition"), env)) ? &unspecified : evaluate_body(in, form, env);
}

static struct value* special_cond(struct interpreter* in, struct value* form, struct frame* env)
{
	for (; form->type == t_pair; form = form->tail) {
		struct value* clause = form->head;
		struct value* test = need(in, &clause, "a condition");
		struct value* value = is_symbol(test, "else") ? &truth : evaluate(in, test, env);
		if (is_true(value))
			return clause->type == t_pair ? evaluate_body(in, clause, env) : value;
	}
	return &unspecified;
}

static struct value* special_and(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* value = &truth;
	for (; form->type == t_pair && is_true(value); form = form->tail)
		value = evaluate(in, form->head, env);
	return value;
}

static struct value* special_or(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* value = &falsehood;
	for (; form->type == t_pair && !is_true(value); form = form->tail)
		value = evaluate(in, form->head, env);
	return value;
}

static struct value* evaluate_let(struct interpreter* in, struct value* form, struct frame* env, bool sequential)
{
	struct value* bindings = need(in, &form, "bindings");
	struct frame* inner = allocate(in, sizeof(*inner));
	inner->parent = env;
	for (; bindings->type == t_pair; bindings = bindings->tail) {
		struct value* binding = bindings->head;
		struct value* name = need(in, &binding, "a name");
		if (name->type != t_symbol)
			fail(in, "expected a name");
		struct value* value = evaluate(in, need(in, &binding, "a value"), sequential ? inner : env);
		define(in, inner, name->string, value);
	}
	return evaluate_body(in, form, inner);
}

/* (let name ((variable value) ...) body ...), a loop: ((letrec ((name (lambda (variable ...) body ...))) name) value ...) */
static struct value* evaluate_named_let(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* name = need(in, &form, "a name");
	struct value* bindings = need(in, &form, "bindings");
	struct value *variables = &nil, *values = &nil, **last_variable = &variables, **last_value = &values;
	struct frame* inner = allocate(in, sizeof(*inner));

	for (; bindings->type == t_pair; bindings = bindings->tail) {
		struct value* binding = bindings->head;
		*last_variable = cons(in, need(in, &binding, "a name"), &nil);
		last_variable = &(*last_variable)->tail;
		*last_value = cons(in, evaluate(in, need(in, &binding, "a value"), env), &nil);
		last_value = &(*last_value)->tail;
	}
	inner->parent = env;
	struct value* loop = special_lambda(in, cons(in, variables, form), inner);
	define(in, inner, name->string, loop);
	return apply(in, loop, values);
}

static struct value* special_let(struct interpreter* in, struct value* form, struct frame* env)
{
	if (form->type == t_pair && form->head->type == t_symbol)
		return evaluate_named_let(in, form, env);
	return evaluate_let(in, form, env, false);
}

static struct value* special_let_sequential(struct interpreter* in, struct value* form, struct frame* env)
{
	return evaluate_let(in, form, env, true);
}

/* Filters */

static struct value* make_filter(struct interpreter* in, uint8_t type)
{
	struct value* v = make(in, t_filter);
	v->filter = allocate(in, sizeof(struct filter));
	v->filter->type = type;
	return v;
}

/* The filters in `list`, lists of filters included, as the children of a new one */
static void collect_filters(struct interpreter* in, struct value* list, struct filter*** last)
{
	for (; list->type == t_pair; list = list->tail) {
		if (list->head->type == t_pair || list->head->type == t_nil) {
			collect_filters(in, list->head, last);
			continue;
		}
		if (list->head->type != t_filter)
			fail(in, "expected a filter");
		struct filter* copy = allocate(in, sizeof(*copy));
		*copy = *list->head->filter;
		copy->next = NULL;
		**last = copy;
		*last = &copy->next;
	}
}

static struct value* combine(struct interpreter* in, uint8_t type, struct value* list)
{
	struct value* v = make_filter(in, type);
	struct filter** last = &v->filter->children;
	collect_filters(in, list, &last);
	if (!v->filter->children)
		fail(in, "expected at least one filter");
	if (type != dserver_sandbox_node_not && !v->filter->children->next)
		*v->filter = *v->filter->children;
	return v;
}

static struct value* builtin_combine(struct interpreter* in, struct value* arguments, const void* data)
{
	const uint8_t type = (uint8_t)(uintptr_t)data;
	if (type == dserver_sandbox_node_not) {
		/* (require-not a b): none of them */
		struct value* any = combine(in, dserver_sandbox_node_any, arguments);
		return combine(in, type, cons(in, any, &nil));
	}
	return combine(in, type, arguments);
}

struct string_filter {
	const char* name;
	uint8_t key;
	uint8_t match;
	const char* base; /* a parameter that is put in front, for the home-... filters */
};

static const char* find_parameter(struct interpreter* in, const char* name)
{
	for (const struct sbpl_parameter* p = in->parameters; p; p = p->next) {
		if (strcmp(p->name, name) == 0)
			return p->value;
	}
	return NULL;
}

static struct value* builtin_string_filter(struct interpreter* in, struct value* arguments, const void* data)
{
	const struct string_filter* kind = data;
	struct value* list = &nil;

	for (; arguments->type == t_pair; arguments = arguments->tail) {
		struct value* argument = arguments->head;
		if (argument->type == t_symbol && kind->key != dserver_sandbox_key_path)
			argument = make_string(in, t_string, argument->string, strlen(argument->string));
		if (argument->type != t_string)
			fail(in, "%s: expected a string", kind->name);
		const char* text = argument->string;
		if (kind->base) {
			const char* base = find_parameter(in, kind->base);
			if (!base)
				fail(in, "%s: the parameter %s is not set", kind->name, kind->base);
			if (kind->match == dserver_sandbox_match_regex)
				fail(in, "%s is not supported", kind->name);
			char* joined = allocate(in, strlen(base) + strlen(text) + 1);
			strcpy(joined, base);
			strcat(joined, text);
			text = joined;
		}
		if (kind->key == dserver_sandbox_key_path && text[0] == '\0')
			fail(in, "%s: empty path", kind->name);
		if (kind->match == dserver_sandbox_match_regex) {
			const char* error;
			sandbox_regex_t* regex = sandbox_regex_compile(text, false, &error);
			if (!regex)
				fail(in, "%s: %s: %s", kind->name, error, text);
			sandbox_regex_free(regex);
		}
		struct value* v = make_filter(in, dserver_sandbox_node_string);
		v->filter->key = kind->key;
		v->filter->match = kind->match;
		v->filter->string = text;
		list = cons(in, v, list);
	}
	if (list->type != t_pair)
		fail(in, "%s: expected a string", kind->name);
	return combine(in, dserver_sandbox_node_any, list);
}

struct number_filter {
	const char* name;
	uint8_t key;
};

static struct value* builtin_number_filter(struct interpreter* in, struct value* arguments, const void* data)
{
	const struct number_filter* kind = data;
	struct value* list = &nil;

	for (; arguments->type == t_pair; arguments = arguments->tail) {
		if (arguments->head->type != t_number)
			fail(in, "%s: expected a number or the name of a constant", kind->name);
		struct value* v = make_filter(in, dserver_sandbox_node_number);
		v->filter->key = kind->key;
		v->filter->number_low = (uint32_t)arguments->head->number;
		v->filter->number_high = (uint32_t)((uint64_t)arguments->head->number >> 32);
		list = cons(in, v, list);
	}
	if (list->type != t_pair)
		fail(in, "%s: expected a value", kind->name);
	return combine(in, dserver_sandbox_node_any, list);
}

/* (remote ip "localhost:*"), (local tcp "*:80"), (remote unix-socket (subpath "/tmp")) */
static struct value* builtin_address_filter(struct interpreter* in, struct value* arguments, const void* data)
{
	const uint8_t end = (uint8_t)(uintptr_t)data;
	struct value* name = need(in, &arguments, "a protocol");
	int protocol = -1;

	for (size_t i = 0; name->type == t_symbol && i < sizeof(protocols) / sizeof(protocols[0]); i++) {
		if (strcmp(protocols[i].name, name->string) == 0)
			protocol = protocols[i].protocol;
	}
	if (protocol < 0)
		fail(in, "expected a protocol (ip, tcp, udp or unix-socket)");

	struct value* v = make_filter(in, dserver_sandbox_node_address);
	v->filter->key = end;
	v->filter->match = (uint8_t)protocol;
	v->filter->number_low = dserver_sandbox_any_host;
	v->filter->number_high = DSERVER_SANDBOX_ANY_PORT;
	if (arguments->type != t_pair)
		return v;

	if (protocol == dserver_sandbox_unix) {
		struct value* paths = &nil;
		for (; arguments->type == t_pair; arguments = arguments->tail) {
			struct value* path = arguments->head;
			if (path->type == t_string) {
				static const struct string_filter literal = { "unix-socket", dserver_sandbox_key_path, dserver_sandbox_match_literal, NULL };
				path = builtin_string_filter(in, cons(in, path, &nil), &literal);
			}
			paths = cons(in, path, paths);
		}
		return combine(in, dserver_sandbox_node_all,
			cons(in, v, cons(in, combine(in, dserver_sandbox_node_any, paths), &nil)));
	}

	struct value* list = &nil;
	for (; arguments->type == t_pair; arguments = arguments->tail) {
		if (arguments->head->type != t_string)
			fail(in, "expected an address such as \"localhost:80\"");
		const char* text = arguments->head->string;
		const char* colon = strrchr(text, ':');
		struct value* address = make_filter(in, dserver_sandbox_node_address);
		*address->filter = *v->filter;
		if (!colon)
			fail(in, "expected a port in the address %s", text);
		if (colon - text == 9 && memcmp(text, "localhost", 9) == 0)
			address->filter->number_low = dserver_sandbox_localhost;
		else if (!(colon - text == 1 && text[0] == '*'))
			fail(in, "the host must be * or localhost in the address %s", text); /* as on macOS */
		if (strcmp(colon + 1, "*") != 0) {
			char* rest;
			unsigned long port = strtoul(colon + 1, &rest, 10);
			if (colon[1] < '0' || colon[1] > '9' || *rest != '\0' || port > 65535)
				fail(in, "bad port in the address %s", text);
			address->filter->number_high = (uint32_t)port;
		}
		list = cons(in, address, list);
	}
	return combine(in, dserver_sandbox_node_any, list);
}

static struct value* special_with(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* result = make(in, t_modifier);
	struct value* name = need(in, &form, "a modifier");
	if (name->type == t_pair) {
		form = name->tail;
		name = name->head;
	}
	if (name->type != t_symbol)
		fail(in, "expected a modifier");
	for (size_t i = 0; i < sizeof(report_modifiers) / sizeof(report_modifiers[0]); i++) {
		if (strcmp(report_modifiers[i], name->string) == 0)
			return result;
	}
	/* Darling cannot let a program out of the sandbox, so this one stays in: stricter than the
	 * profile allows, never less strict. */
	if (strcmp(name->string, "no-sandbox") == 0) {
		result->unconfined = 1;
		return result;
	}
	if (strcmp(name->string, "send-signal") != 0)
		fail(in, "the modifier %s cannot be enforced", name->string);
	struct value* number = evaluate(in, need(in, &form, "a signal"), env);
	if (number->type != t_number || number->number < 1 || number->number > 31)
		fail(in, "expected a signal");
	result->signal = (int)number->number;
	return result;
}

/* Rules */

/* Which operations have what a filter looks at. One that never matches would silently weaken
 * a deny rule, so it is an error, as on macOS. */
static bool operation_has_key(const char* name, const struct filter* f)
{
	static const struct {
		const char* prefix;
		uint64_t keys;
	} table[] = {
#define K(name) (1ull << dserver_sandbox_key_##name)
		{ "file-issue-extension", K(path) | K(extension) | K(vnode_type) },
		{ "file-ioctl", K(path) | K(extension) | K(vnode_type) | K(ioctl_command) | K(file_mode) },
		{ "file-", K(path) | K(extension) | K(vnode_type) | K(file_mode) },
		{ "process-exec", K(path) | K(extension) | K(vnode_type) | K(file_mode) },
		{ "process-info-", K(target) },
		{ "signal", K(target) },
		{ "mach-priv-task-port", K(target) },
		{ "mach-task-name", K(target) },
		{ "mach-issue-extension", K(extension) | K(global_name) },
		{ "mach-", K(global_name) | K(local_name) | K(xpc_service_name) | K(extension) },
		{ "network-", K(path) | K(extension) | K(socket_domain) | K(socket_type) | K(socket_protocol) | K(control_name) },
		{ "system-socket", K(socket_domain) | K(socket_type) | K(socket_protocol) },
		{ "system-fcntl", K(fcntl_command) },
		{ "system-fsctl", K(fsctl_command) },
		{ "system-mac-syscall", K(mac_policy_name) | K(mac_syscall_number) },
		{ "ipc-posix-", K(ipc_posix_name) },
		{ "sysctl-", K(sysctl_name) },
		{ "iokit-", K(iokit_class) | K(iokit_property) | K(iokit_connection) | K(extension) },
		{ "user-preference-", K(preference_domain) },
		{ "managed-preference-", K(preference_domain) },
		{ "authorization-right-obtain", K(right_name) },
		{ "generic-issue-extension", K(extension) },
		{ "job-creation", K(path) },
#undef K
	};

	if (f->type == dserver_sandbox_node_address)
		return strncmp(name, "network-", 8) == 0;
	if (f->type == dserver_sandbox_node_string && f->key == dserver_sandbox_key_system_attribute)
		return true;
	for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
		if (strncmp(name, table[i].prefix, strlen(table[i].prefix)) == 0)
			return (table[i].keys >> f->key) & 1;
	}
	return false;
}

static bool filter_applies(const char* pattern, const struct filter* f)
{
	if (f->type < dserver_sandbox_node_string) {
		for (const struct filter* child = f->children; child; child = child->next) {
			if (!filter_applies(pattern, child))
				return false;
		}
		return true;
	}
	/* macOS takes filters for "default", where they can apply to every operation */
	if (strcmp(pattern, "default") == 0)
		return true;
	for (size_t i = 0; i < OPERATION_COUNT; i++) {
		if (operation_matches(pattern, operations[i].name) && operation_has_key(operations[i].name, f))
			return true;
	}
	return false;
}

static bool filter_has_key(const struct filter* f, int key)
{
	if (f->type == dserver_sandbox_node_string)
		return f->key == key;
	if (f->type < dserver_sandbox_node_string) {
		for (const struct filter* child = f->children; child; child = child->next) {
			if (filter_has_key(child, key))
				return true;
		}
	}
	return false;
}

static bool filter_has_not(const struct filter* f)
{
	if (f->type == dserver_sandbox_node_not)
		return true;
	if (f->type < dserver_sandbox_node_string) {
		for (const struct filter* child = f->children; child; child = child->next) {
			if (filter_has_not(child))
				return true;
		}
	}
	return false;
}

static void add_rule(struct interpreter* in, struct rule rule)
{
	/* iokitd does not say which service a user client is for, so this filter never matches: an
	 * allow rule is stricter than it asks, and what would be less strict does not compile. */
	if (rule.filter && filter_has_key(rule.filter, dserver_sandbox_key_iokit_connection)
		&& (rule.action == dserver_sandbox_deny || filter_has_not(rule.filter)))
		fail(in, "denying an iokit-connection cannot be enforced");
	if (rule.action == dserver_sandbox_deny) {
		for (size_t i = 0; i < OPERATION_COUNT; i++) {
			if ((operations[i].flags & DSERVER_SANDBOX_OP_UNENFORCEABLE) && operation_matches(rule.operation, operations[i].name))
				fail(in, "denying %s cannot be enforced", operations[i].name);
		}
	}
	if (rule.filter && !filter_applies(rule.operation, rule.filter))
		fail(in, "a filter does not apply to the operation %s", rule.operation);

	if (in->rule_count == in->rule_capacity) {
		size_t capacity = in->rule_capacity ? in->rule_capacity * 2 : 64;
		struct rule* rules = allocate(in, capacity * sizeof(*rules));
		if (in->rule_count)
			memcpy(rules, in->rules, in->rule_count * sizeof(*rules));
		in->rules = rules;
		in->rule_capacity = capacity;
	}
	in->rules[in->rule_count++] = rule;
}

struct rule_parts {
	const char* operations[128];
	size_t operation_count;
	struct value* filters;
	int signal;
	int unconfined;
};

static void collect_rule(struct interpreter* in, struct value* list, struct rule_parts* parts)
{
	for (; list->type == t_pair; list = list->tail) {
		struct value* v = list->head;
		switch (v->type) {
			case t_operation:
				if (parts->operation_count == sizeof(parts->operations) / sizeof(parts->operations[0]))
					fail(in, "too many operations in one rule");
				parts->operations[parts->operation_count++] = v->string;
				break;
			case t_filter:
				parts->filters = cons(in, v, parts->filters);
				break;
			case t_modifier:
				if (v->signal)
					parts->signal = v->signal;
				if (v->unconfined)
					parts->unconfined = 1;
				break;
			case t_nil:
				break;
			case t_pair:
				collect_rule(in, v, parts);
				break;
			default:
				fail(in, "expected an operation, a filter or a modifier");
		}
	}
}

static struct value* builtin_rule(struct interpreter* in, struct value* arguments, const void* data)
{
	struct rule_parts parts = { .filters = &nil };
	struct rule rule = { .action = (uint8_t)(uintptr_t)data };

	if (!in->versioned)
		fail(in, "the profile must start with (version 1)");
	collect_rule(in, arguments, &parts);
	if (parts.operation_count == 0)
		fail(in, "expected an operation");
	if (parts.filters->type == t_pair)
		rule.filter = combine(in, dserver_sandbox_node_any, parts.filters)->filter;
	if (in->context) {
		struct value* context = make(in, t_filter);
		context->filter = in->context;
		if (rule.filter) {
			struct value* own = make(in, t_filter);
			own->filter = rule.filter;
			context = combine(in, dserver_sandbox_node_all, cons(in, context, cons(in, own, &nil)));
		}
		rule.filter = context->filter;
	}
	if (parts.signal && rule.action != dserver_sandbox_deny)
		fail(in, "send-signal is only for deny rules");
	for (size_t i = 0; parts.unconfined && i < parts.operation_count; i++) {
		if (rule.action != dserver_sandbox_allow || strncmp(parts.operations[i], "process-exec", strlen("process-exec")) != 0)
			fail(in, "no-sandbox is only for allow rules of process-exec");
	}
	rule.signal = (uint8_t)parts.signal;
	for (size_t i = 0; i < parts.operation_count; i++) {
		rule.operation = parts.operations[i];
		add_rule(in, rule);
		/* the older name, with the class of the user client (codex: (iokit-registry-entry-class "RootDomainUserClient")) */
		if (rule.action == dserver_sandbox_allow && rule.filter && strcmp(rule.operation, "iokit-open*") == 0) {
			struct rule service = { .action = rule.action, .operation = "iokit-open-service" };
			add_rule(in, service);
		}
	}
	return &unspecified;
}

/* Every rule in the body gets the filter as well */
static struct value* special_with_filter(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* filter = evaluate(in, need(in, &form, "a filter"), env);
	if (filter->type != t_filter)
		fail(in, "expected a filter");
	struct filter* outer = in->context;
	if (outer) {
		struct value* v = make(in, t_filter);
		v->filter = outer;
		filter = combine(in, dserver_sandbox_node_all, cons(in, v, cons(in, filter, &nil)));
	}
	in->context = filter->filter;
	struct value* result = evaluate_body(in, form, env);
	in->context = outer;
	return result;
}

/* Functions */

static struct value* builtin_version(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* version = need(in, &arguments, "a version");
	if (version->type != t_number || version->number < 1 || version->number > 3)
		fail(in, "unsupported version");
	in->versioned = true;
	return &unspecified;
}

static struct value* builtin_ignore(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)in;
	(void)arguments;
	(void)data;
	return &unspecified;
}

static struct value* special_debug(struct interpreter* in, struct value* form, struct frame* env)
{
	(void)in;
	(void)form;
	(void)env;
	return &unspecified;
}

static void run(struct interpreter* in, const char* text);

static struct value* builtin_import(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* name = need(in, &arguments, "a file name");
	if (name->type != t_string)
		fail(in, "import: expected a file name");
	if (++in->import_depth > 16)
		fail(in, "import: nested too deeply");
	char* path = sbpl_find_profile(name->string);
	char* text = path ? sbpl_read_file(path) : NULL;
	free(path);
	if (!text)
		fail(in, "import: %s: %s", name->string, strerror(errno));
	/* owned by the interpreter, which an error leaves with longjmp */
	char* copy = allocate(in, strlen(text) + 1);
	strcpy(copy, text);
	free(text);

	const char* file = in->file;
	const int line = in->line, depth = in->depth;
	in->file = name->string;
	in->line = 1;
	run(in, copy);
	in->file = file;
	in->line = line;
	in->depth = depth;
	in->import_depth--;
	return &unspecified;
}

static struct value* builtin_param(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* name = need(in, &arguments, "the name of a parameter");
	if (name->type != t_string)
		fail(in, "param: expected a string");
	const char* value = find_parameter(in, name->string);
	return value ? make_string(in, t_string, value, strlen(value)) : &falsehood;
}

/* What published profiles ask about the system. Neither is so in Darling (sysctl kern.hv_vmm_present
 * is 0), and no check has such a key, so the filter does not match. */
static struct value* special_system_attribute(struct interpreter* in, struct value* form, struct frame* env)
{
	(void)env;
	static const struct string_filter attribute = { "system-attribute", dserver_sandbox_key_system_attribute, dserver_sandbox_match_literal, NULL };
	struct value* name = need(in, &form, "an attribute");
	if (name->type != t_symbol || (strcmp(name->string, "apple-internal") != 0 && strcmp(name->string, "virtual-device") != 0))
		fail(in, "unknown system-attribute");
	return builtin_string_filter(in, cons(in, make_string(in, t_string, name->string, strlen(name->string)), &nil), &attribute);
}

static struct value* special_defined(struct interpreter* in, struct value* form, struct frame* env)
{
	struct value* name = evaluate(in, need(in, &form, "a name"), env);
	if (name->type != t_symbol)
		fail(in, "defined?: expected a quoted name");
	return boolean(look_up(in, name->string, env) != NULL);
}

static struct value* builtin_string_append(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	size_t length = 0;
	for (struct value* a = arguments; a->type == t_pair; a = a->tail) {
		if (a->head->type != t_string)
			fail(in, "string-append: expected a string");
		length += strlen(a->head->string);
	}
	char* text = allocate(in, length + 1);
	for (struct value* a = arguments; a->type == t_pair; a = a->tail)
		strcat(text, a->head->string);
	struct value* v = make(in, t_string);
	v->string = text;
	return v;
}

static struct value* builtin_string_length(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* text = need(in, &arguments, "a string");
	if (text->type != t_string)
		fail(in, "string-length: expected a string");
	return make_number(in, (int64_t)strlen(text->string));
}

/* A string as a regular expression that matches just it */
static struct value* builtin_regex_quote(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* text = need(in, &arguments, "a string");
	if (text->type != t_string)
		fail(in, "regex-quote: expected a string");
	char* quoted = allocate(in, strlen(text->string) * 2 + 1);
	size_t used = 0;
	for (const char* p = text->string; *p; p++) {
		if (strchr("\\.*+?()[]{}^$|", *p))
			quoted[used++] = '\\';
		quoted[used++] = *p;
	}
	return make_string(in, t_string, quoted, used);
}

static bool equal(const struct value* a, const struct value* b)
{
	if (a == b)
		return true;
	if (a->type != b->type)
		return false;
	switch (a->type) {
		case t_nil:
			return true;
		case t_boolean:
		case t_number:
			return a->number == b->number;
		case t_string:
		case t_symbol:
		case t_operation:
			return strcmp(a->string, b->string) == 0;
		case t_pair:
			return equal(a->head, b->head) && equal(a->tail, b->tail);
		default:
			return false;
	}
}

static struct value* builtin_equal(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* a = need(in, &arguments, "a value");
	return boolean(equal(a, need(in, &arguments, "a value")));
}

static struct value* builtin_not(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	return boolean(!is_true(need(in, &arguments, "a value")));
}

static struct value* builtin_is(struct interpreter* in, struct value* arguments, const void* data)
{
	return boolean(need(in, &arguments, "a value")->type == (enum type)(uintptr_t)data);
}

static struct value* builtin_is_list(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* v = need(in, &arguments, "a value");
	while (v->type == t_pair)
		v = v->tail;
	return boolean(v->type == t_nil);
}

static int64_t need_number(struct interpreter* in, struct value** arguments)
{
	struct value* v = need(in, arguments, "a number");
	if (v->type != t_number)
		fail(in, "expected a number");
	return v->number;
}

static struct value* builtin_substring(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* text = need(in, &arguments, "a string");
	if (text->type != t_string)
		fail(in, "substring: expected a string");
	const int64_t length = (int64_t)strlen(text->string), start = need_number(in, &arguments);
	const int64_t end = arguments->type == t_pair ? need_number(in, &arguments) : length;
	if (start < 0 || end < start || end > length)
		fail(in, "substring: out of range");
	return make_string(in, t_string, text->string + start, (size_t)(end - start));
}

/* The base is 10 unless there is another one: 2, 8 or 16. */
static int need_base(struct interpreter* in, struct value* arguments)
{
	const int64_t base = arguments->type == t_pair ? need_number(in, &arguments) : 10;
	if (base != 2 && base != 8 && base != 10 && base != 16)
		fail(in, "expected 2, 8, 10 or 16");
	return (int)base;
}

/* #f for what is no number */
static struct value* builtin_string_to_number(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* text = need(in, &arguments, "a string");
	if (text->type != t_string)
		fail(in, "string->number: expected a string");
	char* end;
	errno = 0;
	const long long number = strtoll(text->string, &end, need_base(in, arguments));
	if (end == text->string || *end != '\0' || errno == ERANGE || isspace((unsigned char)text->string[0]))
		return &falsehood;
	return make_number(in, number);
}

static struct value* builtin_number_to_string(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	const int64_t number = need_number(in, &arguments);
	const int base = need_base(in, arguments);
	char text[66], *p = text + sizeof(text);
	uint64_t rest = number < 0 ? -(uint64_t)number : (uint64_t)number;
	do
		*--p = "0123456789abcdef"[rest % base];
	while ((rest /= base) != 0);
	if (number < 0)
		*--p = '-';
	return make_string(in, t_string, p, (size_t)(text + sizeof(text) - p));
}

static struct value* builtin_arithmetic(struct interpreter* in, struct value* arguments, const void* data)
{
	const char what = *(const char*)data;
	if (what == 'p')
		return boolean(need_number(in, &arguments) > 0);
	if (what == 'z')
		return boolean(need_number(in, &arguments) == 0);
	if (what == '+') {
		uint64_t sum = 0;
		while (arguments->type == t_pair)
			sum += (uint64_t)need_number(in, &arguments);
		return make_number(in, (int64_t)sum);
	}
	const int64_t a = need_number(in, &arguments), b = need_number(in, &arguments);
	switch (what) {
		case '-':
			return make_number(in, (int64_t)((uint64_t)a - (uint64_t)b));
		case '<':
			return boolean(a < b);
		case '>':
			return boolean(a > b);
		case 'l':
			return boolean(a <= b);
		case 'g':
			return boolean(a >= b);
		default:
			return boolean(a == b);
	}
}

static struct value* builtin_list(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)in;
	(void)data;
	return arguments;
}

static struct value* builtin_cons(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* head = need(in, &arguments, "a value");
	return cons(in, head, need(in, &arguments, "a list"));
}

static struct value* builtin_part(struct interpreter* in, struct value* arguments, const void* data)
{
	struct value* v = need(in, &arguments, "a list");
	for (const char* step = data; *step; step++) {
		if (v->type != t_pair)
			fail(in, "expected a longer list");
		v = *step == 'a' ? v->head : v->tail;
	}
	return v;
}

static struct value* builtin_append(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* result = &nil;
	struct value** last = &result;
	for (; arguments->type == t_pair; arguments = arguments->tail) {
		for (struct value* item = arguments->head; item->type == t_pair; item = item->tail) {
			*last = cons(in, item->head, &nil);
			last = &(*last)->tail;
		}
	}
	return result;
}

static struct value* builtin_map(struct interpreter* in, struct value* arguments, const void* data)
{
	struct value* function = need(in, &arguments, "a function");
	struct value* list = need(in, &arguments, "a list");
	if (arguments->type == t_pair)
		fail(in, "only one list is supported");
	struct value* result = &nil;
	struct value** last = &result;
	for (; list->type == t_pair; list = list->tail) {
		struct value* v = apply(in, function, cons(in, list->head, &nil));
		*last = cons(in, v, &nil);
		last = &(*last)->tail;
	}
	return data ? result : &unspecified;
}

static struct value* builtin_apply(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* function = need(in, &arguments, "a function");
	struct value* all = &nil;
	struct value** last = &all;
	for (; arguments->type == t_pair; arguments = arguments->tail) {
		if (arguments->tail->type != t_pair) {
			*last = arguments->head; /* the last argument is the list of the others */
			break;
		}
		*last = cons(in, arguments->head, &nil);
		last = &(*last)->tail;
	}
	return apply(in, function, all);
}

static struct value* builtin_error(struct interpreter* in, struct value* arguments, const void* data)
{
	(void)data;
	struct value* text = need(in, &arguments, "a message");
	fail(in, "%s", text->type == t_string ? text->string : "error");
}

static const struct string_filter string_filters[] = {
#define NAMES(name, key) \
	{ name, key, dserver_sandbox_match_literal, NULL }, \
	{ name "-prefix", key, dserver_sandbox_match_prefix, NULL }, \
	{ name "-regex", key, dserver_sandbox_match_regex, NULL },
	{ "literal", dserver_sandbox_key_path, dserver_sandbox_match_literal, NULL },
	{ "path", dserver_sandbox_key_path, dserver_sandbox_match_literal, NULL },
	{ "path-literal", dserver_sandbox_key_path, dserver_sandbox_match_literal, NULL },
	{ "prefix", dserver_sandbox_key_path, dserver_sandbox_match_prefix, NULL },
	{ "path-prefix", dserver_sandbox_key_path, dserver_sandbox_match_prefix, NULL },
	{ "subpath", dserver_sandbox_key_path, dserver_sandbox_match_subpath, NULL },
	{ "regex", dserver_sandbox_key_path, dserver_sandbox_match_regex, NULL },
	{ "path-regex", dserver_sandbox_key_path, dserver_sandbox_match_regex, NULL },
	{ "path-ancestors", dserver_sandbox_key_path, dserver_sandbox_match_ancestor, NULL },
	{ "home-literal", dserver_sandbox_key_path, dserver_sandbox_match_literal, "_HOME" },
	{ "home-prefix", dserver_sandbox_key_path, dserver_sandbox_match_prefix, "_HOME" },
	{ "home-subpath", dserver_sandbox_key_path, dserver_sandbox_match_subpath, "_HOME" },
	{ "home-regex", dserver_sandbox_key_path, dserver_sandbox_match_regex, "_HOME" },
	{ "extension", dserver_sandbox_key_extension, dserver_sandbox_match_literal, NULL },
	{ "extension-class", dserver_sandbox_key_extension, dserver_sandbox_match_literal, NULL },
	{ "right-name", dserver_sandbox_key_right_name, dserver_sandbox_match_literal, NULL },
	{ "iokit-registry-entry-class", dserver_sandbox_key_iokit_class, dserver_sandbox_match_literal, NULL },
	{ "iokit-user-client-class", dserver_sandbox_key_iokit_class, dserver_sandbox_match_literal, NULL },
	{ "iokit-connection", dserver_sandbox_key_iokit_connection, dserver_sandbox_match_literal, NULL },
	{ "iokit-property", dserver_sandbox_key_iokit_property, dserver_sandbox_match_literal, NULL },
	{ "control-name", dserver_sandbox_key_control_name, dserver_sandbox_match_literal, NULL },
	{ "mac-policy-name", dserver_sandbox_key_mac_policy_name, dserver_sandbox_match_literal, NULL },
	NAMES("global-name", dserver_sandbox_key_global_name)
	NAMES("local-name", dserver_sandbox_key_local_name)
	NAMES("xpc-service-name", dserver_sandbox_key_xpc_service_name)
	NAMES("ipc-posix-name", dserver_sandbox_key_ipc_posix_name)
	NAMES("sysctl-name", dserver_sandbox_key_sysctl_name)
	NAMES("preference-domain", dserver_sandbox_key_preference_domain)
#undef NAMES
};

static const struct number_filter number_filters[] = {
	{ "vnode-type", dserver_sandbox_key_vnode_type },
	{ "target", dserver_sandbox_key_target },
	{ "socket-domain", dserver_sandbox_key_socket_domain },
	{ "socket-type", dserver_sandbox_key_socket_type },
	{ "socket-protocol", dserver_sandbox_key_socket_protocol },
	{ "ioctl-command", dserver_sandbox_key_ioctl_command },
	{ "fcntl-command", dserver_sandbox_key_fcntl_command },
	{ "fsctl-command", dserver_sandbox_key_fsctl_command },
	{ "mac-syscall-number", dserver_sandbox_key_mac_syscall_number },
	{ "file-mode", dserver_sandbox_key_file_mode },
};

static const struct {
	const char* name;
	special_t function;
} specials[] = {
	{ "quote", special_quote },
	{ "define", special_define },
	{ "define-once", special_define_once },
	{ "set!", special_set },
	{ "lambda", special_lambda },
	{ "begin", special_begin },
	{ "if", special_if },
	{ "when", special_when },
	{ "unless", special_unless },
	{ "cond", special_cond },
	{ "and", special_and },
	{ "or", special_or },
	{ "let", special_let },
	{ "let*", special_let_sequential },
	{ "letrec", special_let_sequential },
	{ "with", special_with },
	{ "with-filter", special_with_filter },
	{ "defined?", special_defined },
	{ "system-attribute", special_system_attribute },
	{ "debug", special_debug },
};

static const struct {
	const char* name;
	builtin_t function;
	const void* data;
} builtins[] = {
#define NUMBER(n) ((const void*)(uintptr_t)(n))
	{ "version", builtin_version, NULL },
	{ "allow", builtin_rule, NUMBER(dserver_sandbox_allow) },
	{ "deny", builtin_rule, NUMBER(dserver_sandbox_deny) },
	{ "import", builtin_import, NULL },
	{ "param", builtin_param, NULL },
	{ "disable-callouts", builtin_ignore, NULL },
	{ "disable-full-symbolication", builtin_ignore, NULL },
	{ "require-all", builtin_combine, NUMBER(dserver_sandbox_node_all) },
	{ "require-any", builtin_combine, NUMBER(dserver_sandbox_node_any) },
	{ "require-not", builtin_combine, NUMBER(dserver_sandbox_node_not) },
	{ "remote", builtin_address_filter, NUMBER(dserver_sandbox_remote) },
	{ "to", builtin_address_filter, NUMBER(dserver_sandbox_remote) },
	{ "local", builtin_address_filter, NUMBER(dserver_sandbox_local) },
	{ "from", builtin_address_filter, NUMBER(dserver_sandbox_local) },
	{ "string-append", builtin_string_append, NULL },
	{ "string-length", builtin_string_length, NULL },
	{ "substring", builtin_substring, NULL },
	{ "string->number", builtin_string_to_number, NULL },
	{ "number->string", builtin_number_to_string, NULL },
	{ "regex-quote", builtin_regex_quote, NULL },
	{ "equal?", builtin_equal, NULL },
	{ "eqv?", builtin_equal, NULL },
	{ "eq?", builtin_equal, NULL },
	{ "string=?", builtin_equal, NULL },
	{ "not", builtin_not, NULL },
	{ "string?", builtin_is, NUMBER(t_string) },
	{ "number?", builtin_is, NUMBER(t_number) },
	{ "symbol?", builtin_is, NUMBER(t_symbol) },
	{ "pair?", builtin_is, NUMBER(t_pair) },
	{ "null?", builtin_is, NUMBER(t_nil) },
	{ "list?", builtin_is_list, NULL },
	{ "positive?", builtin_arithmetic, "p" },
	{ "zero?", builtin_arithmetic, "z" },
	{ "+", builtin_arithmetic, "+" },
	{ "-", builtin_arithmetic, "-" },
	{ "<", builtin_arithmetic, "<" },
	{ ">", builtin_arithmetic, ">" },
	{ "<=", builtin_arithmetic, "l" },
	{ ">=", builtin_arithmetic, "g" },
	{ "=", builtin_arithmetic, "=" },
	{ "list", builtin_list, NULL },
	{ "cons", builtin_cons, NULL },
	{ "car", builtin_part, "a" },
	{ "cdr", builtin_part, "d" },
	{ "cadr", builtin_part, "da" },
	{ "cddr", builtin_part, "dd" },
	{ "append", builtin_append, NULL },
	{ "map", builtin_map, "" },
	{ "for-each", builtin_map, NULL },
	{ "apply", builtin_apply, NULL },
	{ "error", builtin_error, NULL },
#undef NUMBER
};

static void define_builtin(struct interpreter* in, const char* name, builtin_t function, const void* data)
{
	struct value* v = make(in, t_builtin);
	v->function = function;
	v->data = data;
	define(in, in->globals, name, v);
}

static void define_globals(struct interpreter* in)
{
	in->globals = allocate(in, sizeof(*in->globals));
	for (size_t i = 0; i < sizeof(specials) / sizeof(specials[0]); i++) {
		struct value* v = make(in, t_special);
		v->special = specials[i].function;
		define(in, in->globals, specials[i].name, v);
	}
	for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++)
		define_builtin(in, builtins[i].name, builtins[i].function, builtins[i].data);
	for (size_t i = 0; i < sizeof(string_filters) / sizeof(string_filters[0]); i++)
		define_builtin(in, string_filters[i].name, builtin_string_filter, &string_filters[i]);
	for (size_t i = 0; i < sizeof(number_filters) / sizeof(number_filters[0]); i++)
		define_builtin(in, number_filters[i].name, builtin_number_filter, &number_filters[i]);
}

static void run(struct interpreter* in, const char* text)
{
	struct reader r = { .in = in, .p = text };
	for (;;) {
		skip_space(&r);
		if (*r.p == '\0')
			return;
		struct value* form = read_form(&r);
		const int line = in->line;
		evaluate(in, form, in->globals);
		in->line = line;
	}
}

/* Writer */

struct writer {
	struct interpreter* in;
	dserver_sandbox_node_t* nodes;
	uint32_t node_count;
	char* strings;
	size_t string_size;
	size_t string_capacity;
};

static size_t count_nodes(struct interpreter* in, const struct filter* f, int depth)
{
	size_t count = 1;
	if (depth > DSERVER_SANDBOX_MAX_DEPTH)
		fail(in, "filters nested too deeply");
	for (const struct filter* child = f->children; child; child = child->next)
		count += count_nodes(in, child, depth + 1);
	return count;
}

static uint32_t write_string(struct writer* w, const char* text)
{
	const size_t length = strlen(text) + 1;
	for (size_t at = 0; at < w->string_size; at += strlen(w->strings + at) + 1) {
		if (strcmp(w->strings + at, text) == 0)
			return (uint32_t)at;
	}
	if (w->string_size + length > w->string_capacity) {
		size_t capacity = (w->string_size + length) * 2;
		char* strings = allocate(w->in, capacity);
		if (w->string_size)
			memcpy(strings, w->strings, w->string_size);
		w->strings = strings;
		w->string_capacity = capacity;
	}
	memcpy(w->strings + w->string_size, text, length);
	w->string_size += length;
	return (uint32_t)(w->string_size - length);
}

static void write_node(struct writer* w, uint32_t at, const struct filter* f)
{
	dserver_sandbox_node_t node = { .type = f->type, .key = f->key, .match = f->match, .a = f->number_low, .b = f->number_high };
	if (f->type == dserver_sandbox_node_string)
		node.a = write_string(w, f->string);
	if (f->children) {
		uint32_t count = 0;
		for (const struct filter* child = f->children; child; child = child->next)
			count++;
		node.a = w->node_count;
		node.b = count;
		w->node_count += count;
		uint32_t next = node.a;
		for (const struct filter* child = f->children; child; child = child->next)
			write_node(w, next++, child);
	}
	w->nodes[at] = node;
}

static void* write_profile(struct interpreter* in, size_t* size)
{
	size_t node_count = 0;
	for (size_t i = 0; i < in->rule_count; i++) {
		if (in->rules[i].filter)
			node_count += count_nodes(in, in->rules[i].filter, 1);
	}

	struct writer w = { .in = in, .nodes = allocate(in, (node_count + 1) * sizeof(*w.nodes)) };
	dserver_sandbox_rule_t* rules = allocate(in, (in->rule_count + 1) * sizeof(*rules));
	for (size_t i = 0; i < in->rule_count; i++) {
		const struct rule* rule = &in->rules[i];
		rules[i] = (dserver_sandbox_rule_t){
			.operation = write_string(&w, rule->operation),
			.action = rule->action,
			.signal = rule->signal,
			.node = DSERVER_SANDBOX_NO_NODE,
		};
		if (rule->filter) {
			rules[i].node = w.node_count++;
			write_node(&w, rules[i].node, rule->filter);
		}
	}

	dserver_sandbox_header_t header = {
		.magic = DSERVER_SANDBOX_MAGIC,
		.rule_count = (uint32_t)in->rule_count,
		.node_count = w.node_count,
		.string_size = (uint32_t)w.string_size,
	};
	const size_t rules_size = in->rule_count * sizeof(*rules), nodes_size = w.node_count * sizeof(*w.nodes);
	*size = sizeof(header) + rules_size + nodes_size + w.string_size;
	if (*size > DSERVER_SANDBOX_MAX_SIZE)
		fail(in, "the profile is too large");
	char* data = malloc(*size);
	if (!data)
		fail(in, "out of memory");
	memcpy(data, &header, sizeof(header));
	memcpy(data + sizeof(header), rules, rules_size);
	memcpy(data + sizeof(header) + rules_size, w.nodes, nodes_size);
	if (w.string_size)
		memcpy(data + sizeof(header) + rules_size + nodes_size, w.strings, w.string_size);
	return data;
}

int sbpl_compile(const char* text, const char* name, const struct sbpl_parameter* parameters,
	void** data, size_t* size, char** error)
{
	struct interpreter* in = calloc(1, sizeof(*in));
	int result = -1;

	if (!in) {
		*error = strdup("out of memory");
		return -1;
	}
	in->parameters = parameters;
	in->file = name;
	in->line = 1;
	if (setjmp(in->failed) == 0) {
		define_globals(in);
		run(in, text);
		if (!in->versioned)
			fail(in, "the profile must start with (version 1)");
		*data = write_profile(in, size);
		result = 0;
	} else {
		*error = strdup(in->message);
	}

	for (struct block* block = in->blocks; block;) {
		struct block* next = block->next;
		free(block);
		block = next;
	}
	free(in);
	return result;
}

char* sbpl_read_file(const char* path)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return NULL;

	size_t used = 0, capacity = 16384;
	char* text = malloc(capacity);
	while (text) {
		ssize_t count = read(fd, text + used, capacity - used - 1);
		if (count < 0 && errno == EINTR)
			continue;
		if (count <= 0) {
			const int saved = errno;
			close(fd);
			text[used] = '\0';
			if (count == 0 && strlen(text) == used)
				return text;
			free(text);
			errno = count < 0 ? saved : EINVAL;
			return NULL;
		}
		used += count;
		if (capacity - used == 1) {
			char* larger = capacity < (64u << 20) ? realloc(text, capacity *= 2) : NULL;
			if (!larger)
				free(text);
			text = larger;
		}
	}
	close(fd);
	errno = ENOMEM;
	return NULL;
}

char* sbpl_find_profile(const char* name)
{
	/* sandbox-exec(1) and sandbox(7) name these folders */
	static const char* const folders[] = {
		"/Library/Sandbox/Profiles", "/System/Library/Sandbox/Profiles", "/usr/share/sandbox",
	};
	static const char* const suffixes[] = { "", ".sb" };

	if (name[0] == '/')
		return strdup(name);
	if (strstr(name, "../")) {
		errno = EINVAL;
		return NULL;
	}
	for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++) {
		for (size_t k = 0; k < 2; k++) {
			char path[1024];
			if (snprintf(path, sizeof(path), "%s/%s%s", folders[i], name, suffixes[k]) >= (int)sizeof(path))
				continue;
			struct stat st;
			if (stat(path, &st) == 0 && S_ISREG(st.st_mode))
				return strdup(path);
		}
	}
	errno = ENOENT;
	return NULL;
}

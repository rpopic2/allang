#include <assert.h>
#include <time.h>
#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#include "allocator.h"
#include "diagnostics.h"
#include "emit.h"
#include "hashmap.h"
#include "mini_hashset.h"
#include "opt.h"
#include "str.h"
#include "types.h"
#include "typesys.h"

#define INT_SIZE 4
#define NO_IMPORT_ALL_SELF "no_import_all_self"

OPT_GENERIC(i64)
enum inclusive {INCL, EXCL};

bool get_store_offset(parser_context *context, reg_t *src, int *out_offset);
bool nullary_op(parser_context *context, regable lhs);
bool stmt_ret_cond(parser_context *restrict context, cond_t cond, const reg_t *restrict cmp_reg, const regable *restrict against);
bool stmt_eret_cond(parser_context *context, cond_t cond, reg_t cmp_reg, regable against);
void parse_block(parser_context *context);
bool control_flow(parser_context *context);
void compare_branch(parser_context *context, cond_t cond, const regable *restrict lhs,
                    const regable *restrict rhs, const token_t *lhs_token, const token_t *rhs_token);
void skip_function(src_t *src);
bool directives(parser_context *context);
void expr_cmp(const reg_t *lhs, const regable* rhs, cond_t cond_optimize);
void named_bcond(parser_context *context, cond_t cond);
enum cond cond_flip(enum cond cond);

static const reg_t FP = (reg_t){ .reg_type = FRAME, .rsize = sizeof (void *) };

u16 lineno = 1;
u8 indent = 0;
bool eof = false;
bool has_compile_err = false;
bool has_compile_warning = false;
bool symbols_any = false;
FILE *object_file;

bool do_airity_check = true;
bool import_all = true;
bool dead_fn_elim = false;
bool link_c = true;

type_t *type_i32;
type_t *type_usize;
type_t *type_comptime_int = &(type_t){.align = 0, .sign = S_SIGNED, .size = 0, .tag = TK_NONE, .name = STR("comptime int")};
type_t *error_type = &(type_t){.align = 0, .sign = S_UNSIGNED, .size = 0, .tag = TK_NONE, .name = STR("error_type")};

HASHMAP_GENERIC(symbol_t, 1024, hash_fnv_1a)
HASHMAP_GENERIC(type_t, 128, hash_fnv_1a)

hashmap_symbol_t fn_ids;
hashmap_type_t types;
const_hashmap_t const_ids;

static char symbol_arena_buf[256 * 1024];
static allocator symbol_arena;

// [ Lexer ]

inline static bool is_id(char c) {
    return isalnum(c) || c == '_';
}


inline static void src_advance(src_t *const src) {
    if (src->cur[0] == '\n') {
        ++lineno;
    }
    ++src->cur;
}

inline static void src_skip_trailing_spaces(src_t *const src) {
    size_t n = 0;
    while (src->cur[n] == ' ')
        ++n;
    if (src->cur[n] == '\n')
        src->cur += n;
}

bool tok(parser_context *context) {
retry:;
    src_t *src = context->src;
    token_t *cur_token = &context->cur_token;
    *cur_token = (token_t){
        .data = src->cur, .end = src->cur, .filename = src->filename,
        .lineno = lineno, .indent = indent
    };

    while (true) {
        if (src->cur > src->end)
            break;

        char c = *src->cur;
        if (c == '"' || c == '\'') {
            const char quote = c;
            do {
                c = *(++src->cur);
                if (c == '\\' && src->cur[1] != '\n') {
                    ++src->cur;
                    c = 0;
                }
            } while (c != quote && c != '\n');
            cur_token->end = ++src->cur;
            src_skip_trailing_spaces(src);
            if (src->cur[0] == '\n') {
                src_advance(src);
            }
            break;
        }

        if (streq(src->cur, "//")) {
            do {
                c = *(++src->cur);
            } while (c != '\n');
            cur_token->data = src->cur;
        }

        c = *src->cur;
        if (c == '}' || c == '{' || c == '!' || c == '[' || c == ']') {
            if (src->cur == cur_token->data) {
                src->cur++;
                cur_token->end++;
                src_skip_trailing_spaces(src);
                if (src->cur[0] == '\n') {
                    src_advance(src);
                }
                break;
            }

            cur_token->end = src->cur;
            break;
        }

        if (c == ',' || c == '\n' || c == ' ' || c == '\0' || c == ';'
                || c == ')' || c == '(') {
            cur_token->end = src->cur;
            if (c != '\n')
                src_skip_trailing_spaces(src);
            src_advance(src);
            break;
        }

        ++src->cur;
    }

    if (src->cur > src->end || cur_token->end > src->end) {
        *cur_token = (token_t){.data = src->end, .end = src->end, .eob = true, .indent = indent, .lineno = lineno, .filename = src->filename};
        eof = true;
        return false;
    }

    if (str_len(cur_token->id) == 0)
        goto retry;

    if (context->start_of_line) {
        context->start_of_line = false;
    }
    if (context->end_of_line) {
        context->start_of_line = true;
    }

    bool end_of_line = src->cur[-1] == '\n';
    if (src->cur[-1] == ')') { // TODO make ')' into a separate token
        end_of_line = src->cur[0] == '\n';
    }

    #if DEBUG_TOKEN
        printd("line %d, indent %d: |", cur_token->lineno, cur_token->indent);
        str_printdnl(cur_token->id);
        printd("|, eol %d, sol %d\n", end_of_line, context->start_of_line);
    #endif

    context->end_of_line = end_of_line;
    if (end_of_line) {
        u8 new_indent = 0;
        context->end_of_line = true;

        while (true) {
            new_indent = 0;
            while (src->cur[0] == '\n') {
                src_advance(src);
            }

            while (src->cur[0] == ' ') {
                src->cur++;
                ++new_indent;
            }

            if (src->cur < src->end && src->cur[0] == '/' && src->cur[1] == '/') {
                while (src->cur < src->end && src->cur[0] != '\n') {
                    src->cur++;
                }
                continue;
            }
            break;
        }

        if (indent % 4 != 0) {
            compile_err(cur_token, "an indentation should be 4 spaces\n");
        }

        if (new_indent > indent) {
            context->cur_token.eob = SOB;
        }
        if (new_indent < indent) {
            context->cur_token.eob = EOB;
        }

        indent = new_indent;

        if (context->indent > cur_token->indent || context->indent > new_indent) {
            context->ended = true;
        }
    }
    return true;
}

void consume_until(parser_context *context, str s) {
    while (tok(context)) {
        str cur = context->cur_token.id;
        if (str_eq(cur, s)) {
            break;
        }
    }
}

void consume_line(parser_context *context) {
    u16 start = lineno;
    while (tok(context)) {
        if (start != lineno)
            break;
    }
}

void consume_block(parser_context *context) {
    const token_t *cur_token = &context->cur_token;
    int start_indent = cur_token->indent;
    tok(context);

    if (cur_token->indent != start_indent + 4) {
        compile_err(cur_token, "indented block expected\n");
    }

    while (true) {
        if (str_len(cur_token->id) == 0)
            return;

        consume_line(context);

        if (cur_token->eob == EOB && cur_token->indent == start_indent + 4) {
            printd("end of a block ret\n\n");
            return;
        }

        tok(context);
    }
}

void consume_line_or_block(parser_context *context) {
    bool one_liner = context->cur_token.end[0] != '\n';
    if (one_liner) {
        consume_line(context);
    } else {
        consume_block(context);
    }
}

bool peek_expect(parser_context *context, const char *s) {
    if (!streq(context->cur_token.end + 1, s)) {
        compile_err(&context->cur_token, "expected %s\n", s);
        return false;
    }
    return true;
}

bool expect(parser_context *context, str expected) {
    if (!str_eq(context->cur_token.id, expected)) {
        compile_err(&context->cur_token, "expected "), str_printerrnl(expected);
        str_printerrnl(STR("but found ")), str_printerr(context->cur_token.id);
        return false;
    }
    return true;
}

inline static bool is_char_token(const token_t *token, char c) {
    return str_len(token->id) == 1 && token->id.data[0] == c;
}

// the current token is the '=' of a store, whose '[' follows in the source
inline static bool at_store(const token_t *token) {
    return is_char_token(token, '=') && token->end[0] == '[';
}

str dot_iter(str *s, char c) {
    const char *begin = s->data;
    if (s->data < s->end && *begin == c)
        ++begin;

    while (s->data < s->end) {
        if ((++s->data)[0] == c)
            break;
    }

    return (str){begin, s->data};
}

bool at_block_end(parser_context *context, bool start_of_line) {
    if (context->cur_token.data == NULL || (start_of_line && context->indent == context->cur_token.indent)) {
        if (start_of_line) {
            context->ended = true;
        }
        return true;
    }
    return false;
}

// [ Literals ]

char char_escape(str s, const token_t *diagnostic)
{
    char c = s.data[0];
    if (c != '\\')
        return c;

    c = s.data[1];
    switch (c) {
    case 'n':
        return '\n';
    case 't':
        return '\t';
    case 'r':
        return '\r';
    case '\\':
        return '\\';
    case '\'':
        return '\'';
    case '"':
        return '"';
    default:;
        i64 number = strtoll(s.data, NULL, 0);
        if (number > (signed)sizeof (char)) {
            compile_err(diagnostic, "%"PRId64" is too large for a char literal", number);
        } else {
            return (char)number;
        }
    }
    return '\0';
}

void literal_string(parser_context *restrict context, const token_t *restrict token) {
    bool escape = emit_need_escaping();
    if (token->end[-1] != '"') {
        compile_err(token, "expected closing \"\n");
    }
    context->reg.rsize = sizeof (char *);
    context->reg.dtype = (dtype_t){.base = hashmap_type_t_tryfind(types, STR("u8"))};
    dtype_wrap(&context->reg.dtype, (declarator_t){.tag = DK_ADDR, .amount = 1});
    pdtype(&context->reg.dtype)
    if (!escape) {
        emit_string_lit(context->reg, (str *)token);
        return;
    }
    str token_str = (str){token->data, token->end};
    size_t len = str_len(token_str);
    char *raw = malloc(len);
    if (!raw)
        malloc_failed();
    iter unescaped = iter_init(raw, len);

    for (const char *p = token->data; p < token->end; p += p[0] == '\\' ? 2 : 1) {
        const str rest = {p, token->end};
        *unescaped.cur++ = char_escape(rest, token);
    }

    str unescaped_s = str_from_iter(&unescaped);
    emit_string_lit(context->reg, &unescaped_s);
    free(unescaped.start);
}

opt_i64 lit_numeric(const token_t *token) {
    i64 value = 0;
    if (isdigit(token->data[0]) || token->data[0] == '-') {
        value = strtoll(token->data, NULL, 0);
    } else if (token->data[0] == '\'') {
        if (token->end[-1] != '\'') {
            compile_err(token, "expected closing \'\n");
        }
        str lit = token->id;
        lit.data += 1;
        value = char_escape(lit, token);
    } else if (str_eq_lit(token->id, "true")) {
        value = 1;
    } else if (str_eq_lit(token->id, "false")) {
        value = 0;
    } else {
        return opt_long_none;
    }
    return opt_i64_some(value);
}

bool is_label_name(str t) {
    if (!islower(t.data[0]) && t.data[0] != '_') {
        return false;
    }
    return true;
}

// [ Type System & Safety Features ]

const char *fund_type_names[] = {
    "u8", "u16", "u32", "u64", "u128", "usize",
    "i8", "i16", "i32", "i64", "i128", "isize",
};
const u8 fund_type_sizes[] = {
    1, 2, 4, 8, 16, sizeof (void *),
    1, 2, 4, 8, 16, sizeof (void *),
};

void register_fund_types(void) {
    size_t fund_types_count = sizeof fund_type_names / sizeof (char *);
    for (size_t i = 0; i < fund_types_count; ++i) {
        str name = STR(fund_type_names[i]);
        type_t s = {
            .size = fund_type_sizes[i],
            .sign = name.data[0] == 'u' ? false : true,
            .tag = TK_FUND,
            .align = (u8)fund_type_sizes[i],
            .name = name,
        };
        type_t *t = hashmap_type_t_overwrite(types, name, &s);
        if (str_eq_lit(name, "i32")) {
            type_i32 = t;
        }
        if (str_eq_lit(name, "usize")) {
            type_usize = t;
        }
    }
}

bool typecheck(const token_t *token, const type_t *ltype, const type_t *rtype) {
    if (!ltype) {
        compile_err(token, "compiler bug: type was null\n");
        return false;
    }
    if (ltype == rtype)
        return true;
    str lname = ltype ? ltype->name : STR("NULL");
    str rname = rtype ? rtype->name : STR("NULL");
    compile_err(token, "type checker: expected type "), str_printerrnl(lname), puterr(", but found "), str_printerr(rname);
    return false;
}

bool typecheck_regable(const token_t *token, const type_t *ltype, const regable *r) {
    if (!ltype) {
        compile_err(token, "compiler bug: type was null\n");
        return false;
    }

    if (r->tag == REG) {
        return typecheck(token, ltype, r->reg.dtype.base);
    } else if (r->tag == VALUE) {
        if (ltype->tag != TK_FUND) {
            compile_err(token, "expected type "),
                str_printerrnl(ltype->name),
                str_printerr(STR(", but found numeric literal\n"));
            return false;
        }
    }
    return true;
}

void reg_typecheck(const token_t *token, const reg_t *lhs, const reg_t *rhs) {
    if (dtype_eq(&lhs->dtype, &rhs->dtype))
        return;
    if (dtype_check(&rhs->dtype, &lhs->dtype))
        return;

    ALLOCATOR_MAKE(alloc, 1024);
    str lname = dtype_to_str(&lhs->dtype, &alloc);
    str rname = dtype_to_str(&rhs->dtype, &alloc);
    compile_err(token, "expected type '");
    str_printerrnl(lname);
    fprintf(stderr, "', but found type '");
    str_printerrnl(rname);
    fprintf(stderr, "'\n");
}

bool arithmetic_typecheck(const token_t *token, reg_t lhs, reg_t rhs) {
    i32 laddr = dtype_tryget_addr(&lhs.dtype);
    i32 raddr = dtype_tryget_addr(&rhs.dtype);

    if (laddr != raddr) {
        compile_err(token, "\t- address of %d indirection(s) expected, but found %d indirection(s)\n", laddr, raddr);
        return false;
    }

    const type_t *const ltype = lhs.dtype.base;
    const type_t *const rtype = rhs.dtype.base;
    if (ltype == rtype)
        return true;

    assert(ltype);
    assert(rtype);
    compile_err(token, "expected type "), str_printerrnl(ltype->name), puterr(", but found "), str_printerr(rtype->name);
    return false;
}

void check_comptime_fits(const token_t *token, const dtype_t *dtype, i64 value) {
    const type_t *const type = dtype->base;
    if (!type || type->tag != TK_FUND || dtype_tryget_addr(dtype) != 0 || type->size >= 8)
        return;
    const unsigned bits = (unsigned)type->size * 8u;
    const i64 min = type->sign == S_SIGNED ? -((i64)1 << (bits - 1)) : 0;
    const i64 max = type->sign == S_SIGNED ? ((i64)1 << (bits - 1)) - 1 : ((i64)1 << bits) - 1;
    if (value >= min && value <= max)
        return;
    compile_err(token, "expected a value of type "), str_printerrnl(type->name);
    fprintf(stderr, " (%lld..%lld), but found %lld\n", (long long)min, (long long)max, (long long)value);
}

reg_t scratch_tmp(const reg_t *dst, const reg_t *type_of) {
    reg_t tmp = {.reg_type = SCRATCH, .rsize = type_of->rsize, .dtype = type_of->dtype};
    if (dst->reg_type == SCRATCH)
        tmp.offset = dst->offset + 1;
    else if (dst->reg_type == RET)
        tmp.offset = 1;
    return tmp;
}

bool is_cmp_op(const char *op) {
    return op[0] == '<' || op[0] == '>' || streq(op, "is");
}

bool resolve_comptime_default(reg_t *const r) {
    if (r->dtype.base != type_comptime_int)
        return false;
    r->dtype.base = type_i32;
    r->rsize = (reg_size)type_i32->size;
    return true;
}

bool resolve_comptime_to(reg_t *const src, const reg_t *const target) {
    if (src->dtype.base != type_comptime_int || target->dtype.base->tag != TK_FUND)
        return false;
    src->dtype.base = target->dtype.base;
    src->rsize = target->rsize;
    return true;
}

bool parse_dtype(parser_context *restrict context, dtype_t *restrict out) {
    const token_t *cur_token = &context->cur_token;
    *out = (dtype_t){0};

    while (true) {
        dtype_kind_t dk = DK_NONE;
        int amount = 1;
        if (str_eq_lit(cur_token->id, "addr")) {
            dk = DK_ADDR;
        } else if (str_eq_lit(cur_token->id, "slice")) {
            dk = DK_SLICE;
        } else if (str_eq_lit(cur_token->id, "!")) {
            dk = DK_CHECK;
            amount = (int)strtoll(cur_token->data + 1, NULL, 0);
            if (amount) {
                tok(context);       
            }
        }

        if (streq(cur_token->id.end, "{"))
            break;
            
        if (dk == DK_NONE)
            break;

        dtype_append(out, (declarator_t){(unsigned)dk, .amount = amount});
        tok(context);
    }

    str iter = cur_token->id;

    char *end_ptr = NULL;
    unsigned long long len = strtoull(iter.data, &end_ptr, 0);
    if (len) {
        iter.data = end_ptr + 1;
    }

    str typename = iter;
    type_t *type = hashmap_type_t_tryfind(types, typename);
    if (!type) {
        compile_err(cur_token, "unknown type "), str_printerr(typename);
        type = error_type;
        return false;
    }
    out->base = type;

    if (len) {
        if (len > INT_MAX)
            compile_err(cur_token, "array length was too big");
        dtype_append(out, (declarator_t){.tag = DK_ARRAY, .amount = (i32)len});
    }

    return true;
}

reg_size get_rsize(const reg_t *reg) {
    if (dtype_tryget_addr(&reg->dtype)) {
        return (reg_size)sizeof (void *);
    }

    if (reg->dtype.base == NULL)
        return 0;
    size_t size = reg->dtype.base->size;
    if (size > MAX_REG_SIZE) {
        compile_err(NULL, "compiler bug: this register size exceeds max register size\n");
        return 0;
    }
    if (size == 0)
        return 0;

    return (reg_size)next_pow2((u32)size);
}

bool checkop(parser_context *restrict context, const reg_t *restrict index_reg, const regable *restrict against, cond_t cond) {
        const token_t *cur_token = &context->cur_token;
    const str *cur_str = &context->cur_token.id;

    if (str_eq_lit(*cur_str, "UNCHECKED"))
        return false;

    if (!str_eq(*cur_str, STR("!"))) {
        compile_err(cur_token, "expected to check bounds with operator !, but found "), str_printerr(*cur_str);
        return false;
    }

    reg_t stash = context->reg;
    tok(context);

    if (stmt_ret_cond(context, cond, index_reg, against)) {
    } else if (stmt_eret_cond(context, cond, *index_reg, *against)) {
    } else if (streq(cur_str->end - 2, "->")) {
        expr_cmp(index_reg, against, cond);
        named_bcond(context, cond);
    } else {
        compile_err(cur_token, "expected to handle check operator\n");
    }
    context->reg = stash;

    return true;
}

bool checkop_err(parser_context *restrict context, reg_t *restrict reg) {
    declarator_t decl = dtype_outer(&reg->dtype);
    if (decl.tag != DK_CHECK)
        return false;

    regable against = (regable){.tag = VALUE, .value = decl.amount};

    bool ok = checkop(context, reg, &against, COND_EQ);
    if (ok)
        dtype_unwrap(&reg->dtype);

    return ok;
}

bool checkop_bounds(parser_context *restrict context, const reg_t *restrict index_reg, const regable *restrict against, enum inclusive inclusive) {
    cond_t cond = inclusive == INCL ? COND_HS : COND_HI;
    return checkop(context, index_reg, against, cond);
}

// [ Name Binding & Aggregates ]

#define UPDATE_IF_GREATER(dst, cmp) (dst) = (cmp) > (dst) ? (cmp) : (dst)

void context_add_nreg(parser_context *context, const dtype_t *dtype) {
    context->nreg_count += dtype_reg_count(dtype);
    UPDATE_IF_GREATER(context->max_nreg_count, context->nreg_count);
}

member_t *find_member(dyn_member_t *members, str name) {
    member_t *it = members->begin;
    for (; it != members->cur; ++it) {
        if (str_eq(name, it->name)) {
            break;
        }
    }

    if (it == members->cur)
        return NULL;

    return it;
}

int find_member_index(const dyn_member_t *members, str name) {
    if (isdigit(name.data[0])) {
        i64 number = strtoll(name.data, NULL, 0);
        return (int)number;
    }

    member_t *it = members->begin;
    int index = 0;
    for (; it != members->cur; ++it, ++index) {
        if (str_eq(name, it->name)) {
            return index;
            break;
        }
    }

    return -1;
}

regable read_regable(str s, const token_t *diagnostic) {
    regable result = (regable){ .value = 0, .tag = NONE };

    if_opt(i64, value, = lit_numeric(diagnostic)) {
        return (regable){.tag = VALUE, .value = value};
    }

    if (!isupper(s.data[0]))
        return (regable){.tag = NONE};

    const str name = dot_iter(&s, '.');

    const const_entry_t *entry = const_hashmap_tryfind(&const_ids, name);
    if (entry != NULL) {
        return (regable){.tag = VALUE, .value = entry->value};
    }

    reg_t *reg = NULL;
    if (!find_id(&local_ids, name, &reg)
        || reg->reg_type == RD_NONE) {
        compile_err(diagnostic, "unknown id "), str_printerr(name);
        return result;
    }
    result.reg = *reg;
    result.tag = REG;

    member_t *member = NULL;
    member_t member_storage;
    type_t *type = reg->dtype.base;
    if (type == NULL || type == error_type)
        return result;

    int array = dtype_tryget(&reg->dtype, DK_ARRAY);
    i32 begin_index = 0;
    while (true) {
        bool is_make_slice = array && streq(s.data, "..");
        if (is_make_slice) {
            s.data += 2;
            char *end_ptr = NULL;
            long long end_index = strtoll(s.data, &end_ptr, 0);
            if (end_ptr == s.data) {
                end_index = array;
            }
            diagnostic_slice(diagnostic, begin_index, end_index, array);
            dtype_unwrap(&result.reg.dtype);
            dtype_wrap(&result.reg.dtype, (declarator_t){.tag = DK_SLICE, .amount = (i32)end_index - begin_index});
            result.reg.rsize = sizeof(void *);
            break;
        }

        str mem_name = dot_iter(&s, '.');
        if (str_empty(&mem_name))
            break;

        int slice = dtype_tryget(&reg->dtype, DK_SLICE);
        if (slice && str_eq_lit(mem_name, "Length")) {
            member_storage = (member_t){
                .name = mem_name,
                .dtype = (dtype_t){
                    .base = type_usize,
                },
                .offset = 1,
            };
            member = &member_storage;
            if (result.reg.reg_type != STACK) {
                result.reg.offset += member_storage.offset;
            }
            break;
        }

        if (array || slice) {
            char *end_ptr = NULL;
            long long index = strtoll(mem_name.data, &end_ptr, 0);
            if (index > INT_MAX) {
                compile_err(diagnostic, "index was too big: %lld", index);
            }
            if (end_ptr == mem_name.data) {
                compile_err(diagnostic, "expected constant number for index\n");
            }
            if (index < 0) {
                compile_err(diagnostic, "expected index greater or equal to zero\n");
                result.tag = NONE;
                break;
            }

            member_storage = (member_t){
                .name = mem_name,
                .dtype = (dtype_t){
                    .base = type,
                },
                .offset = type->size * (size_t)index
            };
            member = &member_storage;
            if (slice) {
                dtype_wrap(&member->dtype, (declarator_t){.tag = DK_SLICE, .amount = (i32)index});
                if (result.reg.reg_type != STACK)
                    result.reg.displacement += (i32)member_storage.offset;
            }
            begin_index = (i32)index;
        } else {
            member = find_member(&type->struct_t.members, mem_name);
            if (member == NULL) {
                char _allocbuf[(1024)];
                allocator _alloc;
                allocator_init(&_alloc, _allocbuf, 1024);
                    
                compile_err(diagnostic, "member '"), str_printerrnl(mem_name), str_printerrnl(STR("' not found in type ")), str_printerr(dtype_to_str((&reg->dtype), &_alloc));
                result.tag = NONE;
                break;
            }
        }

        assert(member);
        type = member->dtype.base;
        bool is_basetype_addr = dtype_tryget_addr(&reg->dtype) > 0;
        bool is_nreg_slice_elem = slice && result.reg.reg_type != STACK;
        if (!is_basetype_addr && !is_nreg_slice_elem) {
            result.reg.offset -= member->offset;
        }
    }

    if (member) {
        size_t mem_size = dtype_size(&member->dtype);
        if (mem_size > MAX_REG_SIZE) {
            compile_err(diagnostic, "this member does not fit in register\n");
        }
        result.reg.rsize = (reg_size)mem_size;
        result.reg.dtype = member->dtype;
        bool is_basetype_addr = dtype_tryget_addr(&reg->dtype) > 0;
        if (is_basetype_addr) {
            dtype_wrap(&result.reg.dtype, (declarator_t){.tag = DK_ADDR, .amount = 1});
            result.reg.displacement += member->offset;
        }
    }
    return result;
}

void check_unassigned(regable lhs, const parser_context *context) {
    target *top = arr_target_top(&context->targets);
    if (!top)
        return;

    reg_t top_reg = *top->reg;
    if (top_reg.reg_type == lhs.reg.reg_type
            && top_reg.offset == lhs.reg.offset
            && !top->target_assigned) {
        const token_t *token = &context->cur_token;
        compile_err(token, "use of unassigned register "), str_printerr(token->id);
    }
}

symbol_t *label_meta(parser_context *context, arr_str *out_param_names) {
    token_t _token = context->cur_token;
    token_t *token = &_token;
    str label = { .data = token->data, .end = token->end - 1 };

    symbol_t symbol = (symbol_t) {
        .name = label,
    };
    reg_t param_scratch[MAX_PARAMS];
    reg_t ret_scratch[MAX_PARAMS];
    u8 param_count = 0;
    u8 ret_count = 0;
    if (out_param_names) {
        arr_str_init(out_param_names);
    }

    bool has_signature = !context->end_of_line;
    if (has_signature) {
        bool parsing_arg = true;
        while (true) {
            tok(context);
            token = &context->cur_token;
            if (str_len(token->id) == 0)
                break;
            if (isupper(token->data[0])) {
                if (parsing_arg) {
                    symbol.airity += 1;
                    if (out_param_names)
                        arr_str_push(out_param_names, token->id);
                } else {
                    symbol.ret_airity += 1;
                }
            } else if (islower(token->data[0]) || token->data[0] == '!') {
                reg_t reg = {
                    .offset = symbol.airity,
                };
                parse_dtype(context, &reg.dtype);
                reg.rsize = get_rsize(&reg);
                if (parsing_arg) {
                    if (param_count >= MAX_PARAMS)
                        compile_err(token, "too many parameters\n");
                    else
                        param_scratch[param_count++] = reg;
                } else {
                    if (ret_count >= MAX_PARAMS)
                        compile_err(token, "too many return values\n");
                    else
                        ret_scratch[ret_count++] = reg;
                }
            } else if (streq(token->data, "=>")) {
                parsing_arg = false;
                symbol.is_fn = true;
            } else {
                compile_err(token, "unknown token "), str_printerr(token->id);
            }
            if (context->end_of_line)
                break;
        }
    }

    symbol.airity = param_count;
    symbol.ret_airity = ret_count;

    hashentry_symbol_t *entry = hashmap_symbol_t_find(fn_ids, label);
    symbol_t *symbol_existing = &entry->value;

    bool is_placeholder = entry->value.is_placeholder;
    symbol.is_called = is_placeholder;
    if (hashentry_symbol_t_valid(entry) && !is_placeholder) {
        if (symbol_existing->airity != symbol.airity || symbol_existing->is_fn != symbol.is_fn) {
            compile_err(token, "incorrect redefinition of fn "), str_printerr(label);
            return NULL;
        }
    } else {
        entry->key = label;
        entry->value = symbol;
        list_reg_t_init(&entry->value.params, &symbol_arena, param_count);
        for (u8 i = 0; i < param_count; ++i)
            list_reg_t_push(&entry->value.params, &param_scratch[i]);
        list_reg_t_init(&entry->value.rets, &symbol_arena, ret_count);
        for (u8 i = 0; i < ret_count; ++i)
            list_reg_t_push(&entry->value.rets, &ret_scratch[i]);
    }

    return symbol_existing;
}

void stmt_label(parser_context *context) {
    arr_str params;
    symbol_t *symbol = label_meta(context, &params);
    if (symbol == NULL)
        return;

    if (!symbol->is_fn && context->symbol && !str_empty(&symbol->name)) {
        emit_label(context->symbol->name, symbol->name, 0);
        return;
    }

    context->symbol = symbol;
    context->name = symbol->name;
    if (dead_fn_elim && !symbol->is_called)
        return;

    if (list_len(&symbol->params) != symbol->airity) {
        printf("expected %td, but %d\n", list_len(&symbol->params), symbol->airity);
        unreachable;
    }

    int regoff = 0;
    for (int i = 0; i < symbol->airity; ++i, ++regoff) {
        reg_t *param = &symbol->params.begin[i];
        reg_size rsize = (reg_size)dtype_size(&param->dtype);
        bool is_fat = false;
        if (rsize > sizeof (void *)) {
            rsize = 8;
            is_fat = true;
        }
        reg_t arg_reg = {
            .reg_type = PARAM,
            .offset = regoff,
            .dtype = param->dtype,
            .rsize = rsize,
        };
        reg_t r = {
            .reg_type = NREG,
            .offset = context->nreg_count,
            .rsize = rsize,
            .dtype = param->dtype,
        };

        context_add_nreg(context, &param->dtype);

        emit_mov_reg(r, arg_reg);
        if (is_fat) {
            arg_reg.offset += 1;
            reg_t r2 = r;
            r2.offset += 1;
            emit_mov_reg(r2, arg_reg);
            regoff += 1;
        }

        str param_name = params.data[i];
        if (!add_id(*local_ids.cur, param_name, &r)) {
            compile_err(&context->cur_token, "parameter ids should be unique\n");
        }
    }

    if (symbol->is_fn) {
        emit_fn(symbol->name);
    }
    symbols_any = true;
}

dyn_agg_member *read_aggregate(allocator *alloc, parser_context *context, dtype_t *dtype) {
    const token_t *token = &context->cur_token;
    const str *s = &context->cur_token.id;

    dyn_member_t members;
    ptrdiff_t member_count;
    bool is_arr = false;
    if (dtype_empty(dtype)) {
        members = dtype->base->struct_t.members;
        member_count = members.cur - members.begin;
    } else if (dtype_outer(dtype).tag == DK_ARRAY) {
        members = (dyn_member_t){0};
        member_count = dtype_outer(dtype).amount;
        is_arr = true;
    } else {
        unreachable;
    }

    dyn_agg_member *args = allocator_alloc(alloc, sizeof (dyn_agg_member));
    dyn_agg_member_reserve(args, member_count + 1);
    memset(args->begin, 0, (size_t)(member_count + 1) * sizeof *args->begin);
    args->cur = args->begin + member_count;
    bool init_zero = false;

    while (true) {
        if (!tok(context))
            break;

        if (s->data[0] == '}')
            break;
        if (s->data[0] != '.') {
            compile_err(token, "'.' and member name expected in struct literal\n");
        }
        if (streq(s->data, ".. 0")){
            tok(context);
            init_zero = true;
            if (s->end[-1] == '}')
                break;
            continue;
        }

        str member_name = *s;
        member_name.data++;

        int index = find_member_index(&members, member_name);
        if (index == -1) {
            char _allocbuf[(1024)];
            allocator _alloc;
            allocator_init(&_alloc, _allocbuf, 1024);
            compile_err(token, "member not found: "), str_printerrnl(member_name), str_printerrnl(STR("in type ")), str_printerr(dtype_to_str((dtype), &_alloc));
            if (!tok(context))
                break;
            continue;
        }
        if (is_arr && index >= member_count) {
            compile_err(token, "array initializer index out of bounds\n");
            if (!tok(context))
                break;
            continue;
        }

        type_t *mem_type;
        if (is_arr) {
            mem_type = dtype->base;
        } else {
            mem_type = members.begin[index].dtype.base;
        }

        if (!tok(context))
            break;

        if (islower(s->data[0])) {
            tok(context);
            expect(context, STR("{"));
        }

        if (s->data[0] == '{') {
            dtype_t inner;
            if (dtype_empty(dtype)) {
                inner = (dtype_t){.base = mem_type};
            } else {
                inner = *dtype;
                dtype_unwrap(&inner);
            }

            dyn_agg_member *aggs = read_aggregate(alloc, context, &inner);
            args->begin[index].tag = AGGREGATE;
            args->begin[index].agg = aggs;
            continue;
        }

        regable r = read_regable(*s, token);
        args->begin[index] = agg_member_from(&r);
        typecheck_regable(token, mem_type, &r);
        if (r.tag == VALUE)
            check_comptime_fits(token, &(dtype_t){.base = mem_type}, r.value);

        if (s->end[-1] == '}')
            break;
    }

    for (ptrdiff_t i = 0; i < member_count; ++i) {
        agg_member *r = &args->begin[i];
        if (r->tag != VALUE && r->tag != REG && r->tag != AGGREGATE) {
            if (!init_zero) {
                compile_err(token, "a field is not initialized: ");
                str_printerr(members.begin[i].name);
            }
            r->tag = VALUE;
            r->value = 0;
        }
    }

    return args;
}

void dyn_slice_access(parser_context *context, const reg_t *lhs, i32 len) {
    printd("slice access\n");

    tok(context);

    token_t rhs_token = context->cur_token;
    str id = rhs_token.id;

    bool is_range = false;
    for (const char *p = rhs_token.id.data; p + 1 < rhs_token.id.end; ++p) {
        if (p[0] == '.' && p[1] == '.') {
            is_range = true;
            break;
        }
    }

    regable _begin = {0};
    regable *begin = &_begin;
    str first = dot_iter(&id, '.');
    if (!str_empty(&first)) {
        (void)dot_iter(&id, '.');
        _begin = read_regable(first, &rhs_token);
    }

    str second = dot_iter(&id, '.');
    regable _end = {0};
    regable *end = &_end;
    if (!str_empty(&second)) {
        _end = read_regable(second, &rhs_token);
    }

    if (begin->tag == VALUE) {
        compile_err(&rhs_token, "todo: not implemented when begin is value\n");
    }
    if (end->tag == VALUE) {
        compile_err(&rhs_token, "todo: not implemented when end is value\n");
    }
    if (begin->tag != REG && end->tag != REG) {
        compile_err(&rhs_token, "at least one should be reg. use static syntax for this.\n");
        return;
    }
    diagnostic_dyn_elem_access(context, begin);

    const bool is_slice = dtype_outer(&lhs->dtype).tag == DK_SLICE;
    reg_t count_reg = *lhs;
    count_reg.offset += 1;
    count_reg.rsize = sizeof (void *);
    const regable length = is_slice
        ? (regable){.tag = REG, .reg = count_reg}
        : (regable){.tag = VALUE, .value = len};

    reg_t dst = context->reg;
    tok(context);
    if (begin->tag != NONE && end->tag != NONE) {
        // the action is emitted by the bounds check, so the ordering check
        // branches to it rather than emitting an action of its own
        const cond_t cond = COND_HI;
        if (checkop_bounds(context, &end->reg, &length, EXCL)) {
            emit_cmp_reg(begin->reg, end->reg, cond);
            emit_branch_cond(cond, context->check_fail_fn, context->check_fail_label, context->check_fail_index);
        }
    } else if (begin->tag != NONE) {
        checkop_bounds(context, &begin->reg, &length, INCL);
    } else if (end->tag != NONE) {
        checkop_bounds(context, &end->reg, &length, EXCL);
    } else {
        unreachable;
    }

    dst.rsize = sizeof (void *);

    reg_t dst2 = dst;
    dst2.rsize = sizeof (void *);
    dst2.offset += 1;

    if (begin->tag != NONE && end->tag == NONE && !is_range) {
        emit_elem_addr(dst, *lhs, begin->reg);
        context->reg.dtype = (dtype_t){.base = lhs->dtype.base};
        dtype_wrap(&context->reg.dtype, (declarator_t){.tag = DK_ADDR, .amount = 1});
    } else {
        if (begin->tag != NONE) {
            emit_elem_addr(dst, *lhs, begin->reg);
            if (end->tag == NONE) {
                begin->reg.rsize = sizeof(void *);
                if (is_slice) {
                    emit_mov_reg(dst2, count_reg);
                } else {
                    emit_mov(dst2, len);
                }
                emit_sub_reg(dst2, dst2, begin->reg);
            } else {
                reg_t tmp_dst2 = dst2;
                tmp_dst2.rsize = begin->reg.rsize;
                emit_sub_reg(tmp_dst2, end->reg, begin->reg);
                tmp_dst2.dtype = begin->reg.dtype;
                if (!dtype_eq(&end->reg.dtype, &begin->reg.dtype)) {
                    compile_err(&rhs_token, "type for begin and end range differs\n");
                }
                emit_mov_reg(dst2, tmp_dst2);
            }
        } else if (end->tag != NONE) {
            emit_sub(dst, FP, lhs->offset);
            emit_mov_reg(dst2, end->reg);
        } else {
            unreachable;
        }
        context->reg.dtype = (dtype_t){.base = lhs->dtype.base};
        dtype_wrap(&context->reg.dtype, (declarator_t){.tag = DK_SLICE, .amount = len});
    }
    context->reg.rsize = sizeof (void *);
}

bool stmt_struct_decl(parser_context *context) {
    const token_t *cur_token = &context->cur_token;
    if (!str_eq_lit(cur_token->id, "struct"))
        return false;

    str struct_name;
    if (cur_token->end[1] != '{') {
        tok(context);
        struct_name = cur_token->id;
    } else {
        struct_name = context->symbol->name;
    }

    printd("struct "),str_printd(context->symbol->name);
    type_t _s = {.name = struct_name, .tag = TK_STRUCT };
    type_t *s = hashmap_type_t_tryadd(types, struct_name, &_s);
    if (!s) {
        s = &_s;
        compile_err(&context->cur_token, "struct with same name already exist: "), str_printerr(struct_name);
    }
    
    str *current = &context->cur_token.id;
    tok(context);
    expect(context, STR("{"));
    while (true) {
        tok(context);
        if (str_empty(current) || current->data[0] == '}')
            break;
        
        str name = *current;
        tok(context);
        if (str_empty(current) || current->data[0] == '}')
            break;
        
        member_t m = {
            .name = name,
        };
        parse_dtype(context, &m.dtype);
        type_t *t = m.dtype.base;
        m.offset = ALIGN_TO(s->size, (size_t)t->align),
        s->size = m.offset + t->size;
        s->align = t->align > s->align ? t->align : s->align;
        dyn_member_t_push(&s->struct_t.members, &m);
    }
    
    s->size = ALIGN_TO(s->size, (size_t)s->align);
    struct_report(s);
    struct_diagram(s, DIAGRAM_SCALE_AUTO);
    return true;
}

void make_struct(reg_t dst, const dtype_t *dtype, const dyn_agg_member *args) {
    const type_t *type = dtype->base;
    const size_t type_size = dtype_size(dtype);
    if (type_size > MAX_REG_SIZE) {
        compile_err(NULL, "compiler bug: type exceeds max reg size (%d)\n", MAX_REG_SIZE);
        return;
    }

    dst.rsize = type->size > 8 ? 8 : (reg_size)type->size;

    int index = 0;
    size_t size = 0;
    bool lo_written = emit_eightbyte_struct(dst, dtype, args, &index, &size, 8);
    if (!lo_written) {
        emit_zero_out(dst);
    }

    if (type_size - size >= 8) {
        dst.offset++;
        bool hi_written = emit_eightbyte_struct(dst, dtype, args, &index, &size, 8);
        if (!hi_written) {
            emit_zero_out(dst);
        }
    }
}

void store_struct(reg_t dst, i64 offset, const dtype_t *dtype, const dyn_agg_member *args) {
    type_t *type = dtype->base;
    const ptrdiff_t member_count = args->cur - args->begin;
    const size_t total_size = dtype_size(dtype);

    bool is_arr = dtype_outer(dtype).tag == DK_ARRAY;

    int index = 0;
    size_t size = 0;
    reg_size rsize = type->size > 8 ? 8 : (reg_size)type->size;

    while (index < member_count) {
        dtype_t member_type;
        if (is_arr) {
            member_type = *dtype;
        } else {
            const dyn_member_t *members = &type->struct_t.members;
            member_type = members->begin[index].dtype;
        }

        if (member_type.base->tag == TK_STRUCT) {
            if (is_arr)
                dtype_unwrap(&member_type);
            const agg_member *arg = args->begin + index;
            if (arg->tag == AGGREGATE) {
                dtype_t inner = {0};
                if (dtype_empty(dtype)) {
                    inner = member_type;
                } else {
                    inner = *dtype;
                    dtype_unwrap(&inner);
                }
                store_struct(dst, offset + (i64)size, &inner, arg->agg);
            } else if (arg->tag == VALUE && arg->value == 0) {
                emit_zerofill(dst, offset + (i64)size, &member_type);
            } else {
                unreachable;
            }
            size += dtype_size(&member_type);
            index += 1;
            continue;
        }

        const size_t chunk_offset = size;
        int start_index = index;
        size_t limit = 8;
        if (is_arr) {
            const size_t remaining = (size_t)(member_count - index) * dtype->base->size;
            const size_t capped = remaining > 8 ? 8 : remaining;
            limit = capped >= 8 ? 8 : capped >= 4 ? 4 : capped >= 2 ? 2 : 1;
        }
        reg_t lo = {.reg_type = SCRATCH, .offset = 0, .rsize = rsize, .dtype = {.base = type}};
        bool lo_written = emit_eightbyte_struct(lo, dtype, args, &index, &size, limit);
        if (start_index == index) {
            compile_err(NULL, "member size expected less than 16, but was %zd. member name: ", dtype_size(&member_type));
            str_printerr(member_type.base->name);
            break;
        }

        if (is_arr) {
            const size_t lo_bytes = size - chunk_offset;
            if (!lo_written) {
                reg_t zero = lo;
                zero.rsize = 8;
                emit_zero_out(zero);
            }
            emit_store_packed(dst, offset + (i64)chunk_offset, lo, lo_bytes);
            continue;
        }

        reg_t hi = lo;
        hi.offset++;
        bool hi_written = false;
        bool has_hi = total_size - size >= 8
                && index < member_count
                && args->begin[index].tag != AGGREGATE;
        if (has_hi) {
            hi_written = emit_eightbyte_struct(hi, dtype, args, &index, &size, 8);
        }
        emit_store_eightbytes(dst, offset + (i64)chunk_offset, lo, lo_written, hi, hi_written, has_hi);
    }
}

void expr_struct(parser_context *context, reg_t target, dtype_t *dtype) {
    const token_t *token = &context->cur_token;

    char buffer[1 << 17];
    allocator alloc;
    allocator_init(&alloc, buffer, sizeof buffer);

    dyn_agg_member *args = read_aggregate(&alloc, context, dtype);

    type_t *type = dtype->base;
    struct_report(type);
    struct_diagram(type, DIAGRAM_SCALE_AUTO);
    struct_expr_report(args, type, 0);

    if (streq(token->end + 1, "=[")) {
        tok(context);
        reg_t src = (reg_t){
            .rsize = (reg_size)type->size,
            .dtype = *dtype,
        };
        int out_offset;
        get_store_offset(context, &src, &out_offset);
        store_struct(FP, -out_offset, dtype, args);
    } else {
        size_t dsize = dtype_size(dtype);
        if (dsize > MAX_REG_SIZE) {
            compile_err(token, "type exceeds max reg size (maybe you might want to store it)\n");
        }
        if (dsize > default_register_size) {
            context->nreg_count += 1;
        }
        make_struct(target, dtype, args);
    }

    dyn_agg_member_free(args);
}

// [ Machine Instructions ]
// { Load and Stores }

target *get_current_target(parser_context *context) {
    const token_t *token = &context->cur_token;
    target *cur_target = arr_target_top(&context->targets);
    if (cur_target == NULL) {
        compile_err(token, "nothing to assign\n");
        return NULL;
    }
    
    if (cur_target->reg->reg_type != NREG) {
        compile_err(token, "target was not nreg\n");
    }
    return cur_target;
}

target *get_current_target_stack(parser_context *context) {
    const token_t *token = &context->cur_token;
    target *cur_target = arr_target_top(&context->targets);
    if (cur_target == NULL) {
        compile_err(token, "nothing to assign\n");
        return NULL;
    }
    
    if (cur_target->reg->reg_type != STACK) {
        compile_err(token, "target was not stack\n");
    }
    return cur_target;
}

void resolve_stack_store_target(parser_context *context, target *cur_target,
        reg_t *src, int *out_offset) {
    reg_t *target_reg = cur_target->reg;

    if (!resolve_comptime_default(src) && src->dtype.base == NULL) {
        src->dtype.base = type_i32;
        src->rsize = (reg_size)type_i32->size;
    }

    target_reg->rsize = src->rsize;
    if (target_reg->dtype.base == NULL) {
        target_reg->dtype = src->dtype;
    }

    if (!cur_target->target_assigned) {
        assert(src->dtype.base);
        assert(src->dtype.base->size);

        size_t size = next_pow2((u32)src->dtype.base->size);
        i32 src_arr = dtype_tryget_arr(&src->dtype);
        if (src_arr) {
            size *= (size_t)src_arr;
        }
        context->stack_size += size;
        if (size > 8) {
            context->stack_size = ALIGN_TO(context->stack_size, 8);
        }
        *out_offset = context->stack_size;

        if (context->stack_slot_count < MAX_STACK_SLOTS) {
            stack_slot_t *slot = &context->stack_slots[context->stack_slot_count++];
            slot->name = cur_target->name;
            slot->type_name = src->dtype.base ? src->dtype.base->name : str_null;
            slot->offset = (size_t)*out_offset;
            slot->size = size;
        }
    } else {
        *out_offset = target_reg->offset;
    }

    target_reg->offset = *out_offset;

    assert(src->rsize);
    cur_target->target_assigned = true;
}

bool read_load_store_offset(parser_context *context, load_store_t kind, reg_t *out_reg, regable *out_offset) {
    const token_t *cur_token = &context->cur_token;
    regable offset_regable = {.tag = VALUE, .value = 0};

    tok(context);
    str s = cur_token->id;

    tok(context);
    if (is_char_token(cur_token, '*')) {
        tok(context);
        offset_regable = read_regable(cur_token->id, cur_token);
        diagnostic_dyn_elem_access(context, &offset_regable);
    }

    regable regable_target;
    if (str_eq_lit(s, "This")) {
        target *t = arr_target_top(&context->targets);
        if (!t) {
            compile_err(cur_token, "nothing to assign\n");
            return false;
        }
        regable_target = (regable){.tag = REG, .reg = *t->reg};
    } else if (str_empty(&s)) {
        target *targ = get_current_target_stack(context);
        if (!targ)
            return false;
        regable_target = (regable){.reg = *targ->reg, .tag = REG};
    } else {
        regable_target = read_regable(s, cur_token);
    }

    if (regable_target.tag == NONE)
        return false;

    if (kind == LOAD)
        check_unassigned(regable_target, context);
    if (regable_target.tag != REG) {
        compile_err(cur_token, "register expected\n");
        return false;
    }

    reg_t reg = regable_target.reg;
    i32 addr = dtype_tryget_addr(&reg.dtype);
    if (reg.reg_type != STACK && addr <= 0) {
        member_t *first = NULL;
        const dtype_t *dtype = &reg.dtype;
        const type_t *type = dtype->base;
        if (dtype_empty(dtype) && type
                && type->tag == TK_STRUCT) {
            const dyn_member_t *m = &type->struct_t.members;
            const dtype_t *cur_dtype = &m->begin->dtype;
            if (m->begin != m->cur && dtype_tryget_addr(cur_dtype)) {
                first = m->begin;
            }
        }

        if (first) {
            reg.dtype = first->dtype;
            reg.offset -= (i32)first->offset;
            reg.rsize = (reg_size)dtype_size(&first->dtype);
        } else if (dtype_outer(dtype).tag == DK_SLICE) {
            reg.rsize = (reg_size)dtype_size(dtype);
        } else {
            compile_err(cur_token, "a register containing addr is expected\n");
        }
    }

    if (offset_regable.tag == VALUE) {
        const declarator_t decl = dtype_outer(&reg.dtype);
        if (decl.tag == DK_SLICE) {
            reg_t count_reg = reg;
            count_reg.offset += 1;
            count_reg.rsize = sizeof (void *);
            // operands are (length, index), so the failing condition is inverted
            checkop(context, &count_reg, &(regable){.tag = VALUE, .value = decl.amount}, COND_LS);
            tok(context);
        }

        size_t stride;
        if (reg.dtype.base == NULL) {
            compile_err(cur_token, "compiler bug: reg type was NULL\n");
            stride = sizeof (i32);
        } else {
            stride = reg.dtype.base->size;
        }
        offset_regable.value *= stride;

        if (reg.reg_type == STACK) {
            offset_regable.value += reg.offset;
            offset_regable.value = -offset_regable.value;
            reg = (reg_t){
                .reg_type = FP.reg_type, .rsize = FP.rsize,
                .dtype = {.base = reg.dtype.base},
            };
            dtype_wrap(&reg.dtype, (declarator_t){.tag = DK_ADDR, .amount = 1});
        }
        offset_regable.value += reg.displacement;
    } else if (offset_regable.tag == REG) {
        declarator_t decl = dtype_outer(&reg.dtype);
        if (decl.tag != DK_ARRAY && decl.tag != DK_SLICE) {
            compile_err(cur_token, "register was not an array\n");
        } else if (decl.tag == DK_SLICE) {
            reg_t count_reg = reg;
            count_reg.offset += 1;
            count_reg.rsize = sizeof(usize);
            tok(context);
            checkop_bounds(context, &offset_regable.reg, &(regable){.tag = REG, .reg = count_reg},
                           INCL);
            tok(context);
        } else {
            tok(context);
            checkop_bounds(context, &offset_regable.reg,
                           &(regable){.tag = VALUE, .value = decl.amount}, INCL);
            tok(context);
        }
    } else
        unreachable;

    if (!is_char_token(cur_token, ']')) {
        compile_err(cur_token, "closing ']' expected, but found "), str_printerr(cur_token->id);
    }

    *out_offset = offset_regable;
    *out_reg = reg;
    return true;
}

bool do_store(const regable *restrict lhs, parser_context *restrict context) {
    const token_t *token = &context->cur_token;

    tok(context);

    if (token->end[0] == ']') {
        tok(context);
        target *targ = get_current_target_stack(context);
        if (!targ)
            return true;

        int offset;
        if (lhs->tag == VALUE) {
            reg_t src = (reg_t){
                .reg_type = SCRATCH, .offset = context->reg.offset,
                .rsize = context->reg.rsize,
                .dtype = {.base = context->reg.dtype.base},
            };
            resolve_stack_store_target(context, targ, &src, &offset);
            check_comptime_fits(token, &src.dtype, lhs->value);
            reg_t dst = FP;
            dst.dtype = src.dtype;
            dst.rsize = src.rsize;
            emit_str_imm(dst, lhs->value, -offset);
        } else {
            reg_t src = lhs->reg;
            if (src.reg_type != SCRATCH) {
                nullary_op(context, *lhs);
                src = context->reg;
            }
            resolve_stack_store_target(context, targ, &src, &offset);
            emit_str_reg(FP, src, -offset);
        }
        return true;
    }

    while (true) {
        reg_t dst;
        regable offset;
        if (!read_load_store_offset(context, STORE, &dst, &offset))
            return true;

        reg_t src;
        const bool src_is_imm = lhs->tag == VALUE;
        if (lhs->tag == VALUE) {
            src = (reg_t){
                .reg_type = SCRATCH, .offset = context->reg.offset,
                .rsize = context->reg.rsize,
                .dtype = {.base = context->reg.dtype.base},
            };
            check_comptime_fits(token, &(dtype_t){.base = dst.dtype.base}, lhs->value);

            if (dst.dtype.base->tag == TK_FUND && src.dtype.base == type_comptime_int) {
                src.dtype = dst.dtype;

                if (dst.dtype.base->size > MAX_REG_SIZE) {
                    compile_err(NULL, "compiler bug: this register size exceeds max register size\n");
                    src.rsize = 4;
                } else {
                    src.rsize = (reg_size)dst.dtype.base->size;
                }
            }
        } else if (lhs->tag == REG) {
            src = lhs->reg;
            dst.dtype.base = lhs->reg.dtype.base;
        } else {
            unreachable;
        }
        typecheck(token, dst.dtype.base, src.dtype.base);

        printd("binary_op:store\n");
        if (offset.tag == REG) {
            declarator_t outer = dtype_outer(&dst.dtype);
            // TODO tmp solution
            if (outer.tag == DK_ADDR) {
                dtype_unwrap(&dst.dtype);
                outer = dtype_outer(&dst.dtype);
            }
            if (outer.tag == DK_ARRAY || outer.tag == DK_SLICE) {
                if (src_is_imm)
                    emit_mov(src, lhs->value);
                emit_array_access(dst, src, offset.reg, STORE);
            } else if (src_is_imm) {
                emit_str_imm_regoff(dst, lhs->value, offset.reg);
            } else {
                emit_str_regoff(dst, src, offset.reg);
            }
        } else if (src_is_imm) {
            emit_str_imm(dst, lhs->value, (int)offset.value);
        } else {
            emit_str_reg(dst, src, (int)offset.value);
        }

        if (!streq(token->end + 1, "=["))
            break;
        tok(context);
        tok(context);
    }
    return true;
}

bool binary_op_store(const regable *restrict lhs, parser_context *restrict context) {
    const token_t *token = &context->cur_token;
    if (!streq(token->end + 1, "=["))
        return false;
    tok(context);
    return do_store(lhs, context);
}

bool get_store_offset(parser_context *context, reg_t *src, int *out_offset) {
    const token_t *token = &context->cur_token;
    *out_offset = 0;

    if (!at_store(token))
        return false;

    tok(context);
    tok(context);

    target *cur_target;
    reg_t indexed_target;
    if (is_char_token(token, ']')) {
        cur_target = arr_target_top(&context->targets);
        if (cur_target == NULL) {
            compile_err(token, "nothing to store to\n");
            return true;
        } else if (cur_target->reg->reg_type != STACK) {
            compile_err(token, "target is not a stack variable\n");
            return true;
        }
    } else if (isupper(token->id.data[0])) {
        regable resolved = read_regable(token->id, token);
        tok(context);
        if (!is_char_token(token, ']')) {
            compile_err(token, "closing ']' expected\n");
        }
        if (resolved.tag != REG) {
            return true;
        }

        indexed_target = resolved.reg;
        cur_target = &(target){.target_assigned = true, .reg = &indexed_target};

    } else {
        compile_err(token, "store target expected\n");
        return true;
    }

    resolve_stack_store_target(context, cur_target, src, out_offset);
    return true;
}

void expr_load_elem(parser_context *context, reg_t *dst, reg_t src, regable offset) {
    printd("%s\n", __func__);
    dtype_t *dtype = &src.dtype;

    // TODO tmp poppin'
    if (dtype_outer(dtype).tag == DK_ADDR) {
        dtype_unwrap(dtype);
    }

    const declarator_t decl = dtype_outer(dtype);
    if (decl.tag != DK_ARRAY && decl.tag != DK_SLICE) {
        compile_err(&context->cur_token, "this is not an array or a slice\n");
    }

    type_t *elem_type = dtype->base;
    if (offset.tag == VALUE) {
        compile_err(&context->cur_token, "use static bound checked syntax\n");
        return;
    }

    if (decl.tag == DK_ARRAY && decl.amount <= 0) {
        compile_err(&context->cur_token, "array access out of bounds\n");
    }

    reg_t off = offset.reg;
    dst->rsize = (reg_size)elem_type->size;
    src.rsize = (reg_size)elem_type->size;
    dst->dtype = dtype_unwrap_dup(dtype);
    emit_array_access(*dst, src, off, LOAD);
}

bool expr_load(parser_context *context) {
    token_t *token = &context->cur_token;

    if (!is_char_token(token, '['))
        return false;

    reg_t *dst = &context->reg;
    reg_t src;
    regable offset;
    if (!read_load_store_offset(context, LOAD, &src, &offset))
        return true;

    if (!src.dtype.base) {
        compile_err(token, "compiler bug: type you are trying to load is null\n");
        return true;
    }

    if (dtype_tryget_arr(&src.dtype)
            || (offset.tag == REG && dtype_outer(&src.dtype).tag == DK_SLICE)) {
        expr_load_elem(context, dst, src, offset);
        return true;
    }

    if (src.dtype.base->size > MAX_REG_SIZE) {
        compile_err(&context->cur_token, "cannot load object of size bigger than 16 bytes to register\n");
        printd("array: %d, type_size: %zd, rsize: %d\n", dtype_tryget_arr(&src.dtype), src.dtype.base->size, src.rsize);
        printd("memb_cnt: %zd\n", src.dtype.base->struct_t.members.cur - src.dtype.base->struct_t.members.begin);
        str_printd(src.dtype.base->name);
    }

    size_t load_size = src.dtype.base->size;
    if (load_size > MAX_REG_SIZE) {
        compile_err(token, "the object you are trying to load does not fit in a register (size was %zd). consider using memcpy\n", load_size);
        return true;
    }

    dst->rsize = (reg_size)load_size;
    src.rsize = (reg_size)load_size;
    dst->dtype = dtype_unwrap_dup(&src.dtype);
    if (offset.tag == VALUE) {
        emit_ldr(*dst, src, (int)offset.value);
    } else {
        emit_ldr_reg(*dst, src, offset.reg);
    }
    printd("%s\n", __func__);
    return true;
}

// { Data Processing }

bool binary_op(parser_context *restrict context, regable *restrict lhs) {
    char op_char = context->cur_token.id.end[1];
    const char *op_ptr = context->cur_token.id.end + 1;
    if (op_char != '+' && op_char != '-' && op_char != '*' && op_char != '<' && op_char != '>'
        && !streq(op_ptr, "shl") && !streq(op_ptr, "is")) {
        return false;
    }

    token_t lhs_token = context->cur_token;
    tok(context);
    token_t op_token = context->cur_token;

    if (lhs->tag == REG) {
        declarator_t decl = dtype_outer(&lhs->reg.dtype);
        if (op_token.data[0] == '*'
            && (decl.tag == DK_ARRAY || decl.tag == DK_SLICE)) {
            dyn_slice_access(context, &lhs->reg, decl.amount);
            *lhs = (regable){.tag = REG, .reg = context->reg};
            return true;
        }
    }

    tok(context);
    token_t rhs_token = context->cur_token;
    regable rhs = read_regable(rhs_token.id, &rhs_token);

    if (lhs->tag == VALUE) {
        if (rhs.tag == REG) {
            check_comptime_fits(&lhs_token, &rhs.reg.dtype, lhs->value);
            context->reg.rsize = rhs.reg.rsize;
            context->reg.dtype = rhs.reg.dtype;
        }
    } else if (lhs->tag == REG) {
        if (rhs.tag == REG) {
            arithmetic_typecheck(&rhs_token, lhs->reg, rhs.reg);
            context->reg.dtype = lhs->reg.dtype;
            context->reg.rsize = lhs->reg.rsize;
        } else if (rhs.tag == VALUE) {
            check_comptime_fits(&rhs_token, &lhs->reg.dtype, rhs.value);
            if (!is_cmp_op(op_token.data))
                context->reg.dtype = lhs->reg.dtype;
            context->reg.rsize = lhs->reg.rsize;
        }
    }

    if (rhs.tag == NONE) {
        compile_err(&rhs_token, "expected operand, but found "), str_printerr(rhs_token.id);
        compile_err(&lhs_token, "lhs was: "), str_printerr(lhs_token.id);
        compile_err(&lhs_token, "operator was: "), str_printerr(op_token.id);
        *lhs = (regable){.tag = REG, .reg = context->reg};
        return true;
    } else if (rhs.tag == REG && rhs.reg.reg_type == NREG) {
        check_unassigned(rhs, context);
    }

    const bool is_addsub = op_token.data[0] == '+' || op_token.data[0] == '-';
    regable *imm = NULL;
    const reg_t *imm_type = NULL;
    if (lhs->tag == REG && rhs.tag == VALUE && (is_addsub || is_cmp_op(op_token.data))) {
        imm = &rhs;
        imm_type = &lhs->reg;
    } else if (lhs->tag == VALUE && rhs.tag == REG && is_addsub) {
        imm = lhs;
        imm_type = &rhs.reg;
    }
    if (imm && !emit_imm_fits(imm->value)) {
        const reg_t tmp = scratch_tmp(&context->reg, imm_type);
        emit_mov(tmp, imm->value);
        *imm = (regable){.tag = REG, .reg = tmp};
    }

    if (op_token.data[0] == '+') {
        if (lhs->tag == VALUE && rhs.tag == VALUE) {
            lhs->value += rhs.value;
        } else if (lhs->tag == VALUE && rhs.tag == REG) {
            emit_add(context->reg, rhs.reg, lhs->value);
        } else if(lhs->tag == REG && rhs.tag == VALUE) {
            emit_add(context->reg, lhs->reg, rhs.value);
        } else if (lhs->tag == REG && rhs.tag == REG) {
            emit_add_reg(context->reg, lhs->reg, rhs.reg);
        } else unreachable;
    } else if (op_token.data[0] == '-') {
        if (lhs->tag == VALUE && rhs.tag == VALUE) {
            lhs->value -= rhs.value;
        } else if (lhs->tag == VALUE && rhs.tag == REG) {
            const reg_t tmp = scratch_tmp(&context->reg, &rhs.reg);
            emit_mov(tmp, lhs->value);
            emit_sub_reg(context->reg, tmp, rhs.reg);
        } else if(lhs->tag == REG && rhs.tag == VALUE) {
            emit_sub(context->reg, lhs->reg, rhs.value);
        } else if (lhs->tag == REG && rhs.tag == REG) {
            emit_sub_reg(context->reg, lhs->reg, rhs.reg);
        } else unreachable;
    } else if (streq(op_token.data, "shl")) {
        if (lhs->tag == VALUE && rhs.tag == VALUE) {
            if (rhs.value < 0 || rhs.value > 63) {
                compile_err(&rhs_token, "expected a shift amount (0..63), but found %lld\n", (long long)rhs.value);
            } else {
                lhs->value = (i64)((u64)lhs->value << rhs.value);
            }
        } else if (lhs->tag != REG) {
            compile_err(&lhs_token, "expected register on the left hand side\n");
        } else if (rhs.tag == VALUE) {
            emit_lsl(context->reg, lhs->reg, rhs.value);
        } else if (rhs.tag == REG) {
            compile_err(&lhs_token, "lslv not implemented\n");
        }
    } else if (streq(op_token.data, "is")) {
        cond_t cond = streq(op_token.data + 2, "nt") ? COND_NE : COND_EQ;
        compare_branch(context, cond, lhs, &rhs, &lhs_token, &rhs_token);
    } else if (op_token.data[0] == '<' || op_token.data[0] == '>') {
        bool is_gt = op_token.data[0] == '>';
        bool has_eq = op_token.data[1] == '=';
        bool is_unsigned = lhs->tag == REG
            && lhs->reg.dtype.base != NULL
            && lhs->reg.dtype.base->sign == S_UNSIGNED;

        cond_t cond;
        if (is_unsigned) {
            if (is_gt && !has_eq)
                cond = COND_HI;
            else if (is_gt && has_eq)
                cond = COND_HS;
            else if (!is_gt && !has_eq)
                cond = COND_LO;
            else
                cond = COND_LS;
        } else {
            if (is_gt && !has_eq)
                cond = COND_GT;
            else if (is_gt && has_eq)
                cond = COND_GE;
            else if (!is_gt && !has_eq)
                cond = COND_LT;
            else
                cond = COND_LE;
        }

        compare_branch(context, cond, lhs, &rhs, &lhs_token, &rhs_token);
    } else {
        compile_err(&op_token, "unknown binray operator "), str_printerr(op_token.id);
    }
    if (lhs->tag != VALUE || rhs.tag != VALUE || is_cmp_op(op_token.data)) {
        *lhs = (regable){.tag = REG, .reg = context->reg};
    }
    printd("binary_op\n");
    return true;
}

bool nullary_op(parser_context *context, regable lhs) {
    const token_t *token = &context->cur_token;
    printd("nullary op\n");
    if (lhs.tag == VALUE) {
        check_comptime_fits(token, &context->reg.dtype, lhs.value);
        context->reg.rsize = get_rsize(&context->reg);
        emit_mov(context->reg, lhs.value);
    } else if (lhs.tag == REG) {
        const reg_t *nreg = &lhs.reg;
        register_dst reg_type = nreg->reg_type;
        if (reg_type == NREG) {
            context->reg.dtype = nreg->dtype;
            context->reg.rsize = nreg->rsize;
            if (nreg->dtype.base == NULL) {
                compile_err(token, "use of unassigned register "), str_printerr(token->id);
                return true;
            }

            emit_mov_reg(context->reg, lhs.reg);
            if (dtype_outer(&nreg->dtype).tag == DK_SLICE) {
                reg_t src_len = lhs.reg;
                src_len.offset += 1;
                src_len.rsize = sizeof (void *);
                reg_t dst_len = context->reg;
                dst_len.offset += 1;
                dst_len.rsize = sizeof (void *);
                emit_mov_reg(dst_len, src_len);
            }
        } else if (reg_type == STACK) {
            context->reg.rsize = sizeof (void *);
            if (nreg->dtype.base == NULL) {
                compile_err(token, "taking address of stack object with unknown type\n");
            }

            context->reg.dtype = nreg->dtype;
            const declarator_t outer = dtype_outer(&nreg->dtype);
            if (outer.tag != DK_SLICE) {
                dtype_wrap(&context->reg.dtype, (declarator_t){.tag = DK_ADDR, .amount = 1});
            }
            emit_sub(context->reg, FP, nreg->offset);
            if (outer.tag == DK_SLICE) {
                reg_t dst = context->reg;
                dst.offset += 1;
                emit_mov(dst, outer.amount);
            }
        } else {
            nop;
        }
    } else {
        unreachable;
    }
    return false;
}

bool expr_chain(parser_context *context, regable acc) {
    while (binary_op(context, &acc)) {

    }
    if (binary_op_store(&acc, context))
        return true;

    return nullary_op(context, acc);
}

bool expr(parser_context *context) {
    bool explicit_type = context->cur_token.end[0] == '{';
    dtype_t dtype = {0};
    if (explicit_type) {
        bool unknown = false;
        parse_dtype(context, &dtype);
        context->reg.dtype = dtype;

        tok(context);
        expect(context, STR("{"));

        if (unknown) {
            while (tok(context)) {
                if (context->cur_token.data[0] == '}')
                    break;
            }
            return true;
        }

        const type_t *type = dtype.base;
        i32 len = dtype_tryget_arr(&dtype);

        context->reg.rsize = (reg_size)type->size;
        if (len) {
            unsigned long long arr_size = context->reg.rsize * (unsigned long long)len;
            context->reg.rsize = arr_size > 8 ? 8 : (reg_size)arr_size;
            expr_struct(context, context->reg, &dtype);
            return true;
        } else if (type->tag == TK_STRUCT) {
            expr_struct(context, context->reg, &dtype);
            return true;
        }
        tok(context);
    }

    token_t _token = context->cur_token;
    token_t *token = &_token;

    if (token->data[0] == '"') {
        literal_string(context, token);
        return true;
    }

    if (expr_load(context)) {
        if (context->cur_token.end[1] == '!') {
            tok(context);
            bool ok = checkop_err(context, &context->reg);
            if (!ok)
                compile_err(token, "nothing to check\n");
        }
        if (context->cur_token.end[0] == ' ') {
            regable lhs = {.tag = REG, .reg = context->reg};
            expr_chain(context, lhs);
        }
        return true;
    }

    str lhs_name = token->id;
    regable lhs = read_regable(lhs_name, token);
    if (lhs.tag == NONE)
        return false;

    if (lhs.tag == REG && lhs.reg.reg_type == NREG) {
        check_unassigned(lhs, context);
    }

    if (!explicit_type && context->reg.dtype.base == NULL) {
        context->reg.rsize = 0;
        context->reg.dtype = (dtype_t){.base = type_comptime_int};
    }

    if (binary_op_store(&lhs, context)) {

    } else if (expr_chain(context, lhs)) {

    }

    if (explicit_type) {
        tok(context);
        expect(context, STR("}"));
        const reg_t src = context->reg;
        context->reg.dtype = dtype;
        if (dtype_empty(&dtype) && dtype.base->tag == TK_FUND) {
            context->reg.rsize = (reg_size)dtype.base->size;
            if (src.rsize < context->reg.rsize)
                emit_mov_reg(context->reg, src);
        }
    }

    if (context->cur_token.end[1] == '!') {
        reg_t *reg = NULL;
        if (!find_id(&local_ids, lhs_name, &reg)
            || reg->reg_type == RD_NONE) {
            compile_err(token, "unknown id "), str_printerr(lhs_name);
        }

        tok(context);
        bool ok = checkop_err(context, reg);
        if (!ok)
            compile_err(token, "nothing to check with "), str_printerr(lhs_name);
    }

    return true;
}

int expr_line(parser_context *context) {
    token_t *token = &context->cur_token;
    if (token->data == NULL)
        return 0;
    const dtype_t prev_dtype = context->reg.dtype;
    context->reg.dtype = (dtype_t){0};
    bool ok = expr(context);
    if (!ok) {
        context->reg.dtype = prev_dtype;
        return 0;
    }

    while (token->end[0] == ',' && isspace(token->end[1])) {
        context->reg.offset += dtype_reg_count(&context->reg.dtype);
        printd(", ");
        tok(context);
        *token = context->cur_token;
        str_printd(token->id);
        context->reg.dtype = (dtype_t){0};
        ok = expr(context);
        if (!ok)
            break;
    }

    int expr_count = context->reg.offset + dtype_reg_count(&context->reg.dtype);
    if (context->cur_token.end[0] == '\n') {
        context->reg.offset = 0;
        context->reg.reg_type = SCRATCH;
    }
    return expr_count;
}

void read_and_check_types(parser_context *context, list_reg_t *rets) {
    const token_t *token = &context->cur_token;
    reg_t *rets_it = rets->begin;
    int actual = 0;

    do {
        tok(context);
        if (rets_it < rets->cur) {
            context->reg.dtype = rets_it->dtype;
            context->reg.rsize = rets_it->rsize;
        } else {
            context->reg.dtype = (dtype_t){0};
        }
        if (!expr(context))
            break;

        context->reg.rsize = get_rsize(&context->reg);
        if (rets_it < rets->cur) {
            resolve_comptime_to(&context->reg, rets_it);
            reg_typecheck(&context->cur_token, rets_it, &context->reg);
        }
        rets_it += 1;
        actual += 1;

        context->reg.offset += dtype_reg_count(&context->reg.dtype);
    } while (token->end[0] == ',' && isspace(token->end[1]));

    if (rets_it != rets->end) {
        isize expected = list_len(rets);
        compile_err(token, "expected %zd register(s), but found %d\n", expected, actual);
    }
}

void expr_cmp(const reg_t *lhs, const regable* rhs, cond_t cond_optimize) {
    if (rhs->tag == REG) {
        emit_cmp_reg(*lhs, rhs->reg, cond_optimize);
    } else {
        emit_cmp(*lhs, rhs->value);
    }
}

bool stmt_ret_pre(parser_context *context) {
    const token_t *token = &context->cur_token;

    bool start_of_line = context->start_of_line;
    if (!str_eq_lit(token->id, "ret"))
        return false;

    context->reg.reg_type = RET;
    context->reg.offset = 0;

    if (context->cur_token.end[0] == ' ') {
        read_and_check_types(context, &context->symbol->rets);
    }

    if (context->indent == 0)
        at_block_end(context, start_of_line);

    return true;
}

bool stmt_ret(parser_context *context) {
    if (!stmt_ret_pre(context))
        return false;
    context->returns_on_exit = true;
    if (!context->ended) {
        context->has_branched_ret = true;
        emit_branch(context->symbol->name, STR("ret"), 0);
    }
    return true;
}

bool stmt_ret_cond(parser_context *restrict context, cond_t cond, const reg_t *restrict cmp_reg, const regable *restrict against) {
    if (!str_eq_lit(context->cur_token.id, "ret"))
        return false;

    expr_cmp(cmp_reg, against, cond);
    context->has_branched_ret = true;

    if (context->cur_token.end[0] != ' ') {
        stmt_ret_pre(context);
        emit_branch_cond(cond, context->symbol->name, STR("ret"), 0);
        context->check_fail_fn = context->symbol->name;
        context->check_fail_label = STR("ret");
        context->check_fail_index = 0;
        return true;
    }

    const int skip = context->unnamed_labels++;
    const int fail = context->unnamed_labels++;
    emit_branch_cond(cond_flip(cond), context->name, STR("lbb"), skip);
    emit_label(context->name, STR("lbb"), fail);
    stmt_ret_pre(context);
    emit_branch(context->symbol->name, STR("ret"), 0);
    emit_label(context->name, STR("lbb"), skip);
    context->check_fail_fn = context->name;
    context->check_fail_label = STR("lbb");
    context->check_fail_index = fail;
    return true;
}

bool stmt_eret(parser_context *context) {
    if (!str_eq_lit(context->cur_token.id, "eret"))
        return false;

    reg_t ret = *context->symbol->rets.begin;
    ret.reg_type = RET;
    ret.offset = 0;
    declarator_t decl = dtype_outer(&ret.dtype);
    if (decl.tag != DK_CHECK) {
        compile_err(&context->cur_token, "a frontmost check(!) annotation is expected for the return type when using eret statement.\n");
    }
    
    emit_mov(ret, decl.amount);
    context->has_branched_ret = true;
    context->returns_on_exit = true;
    emit_branch(context->symbol->name, STR("ret"), 0);
    return true;
}

bool stmt_eret_cond(parser_context *context, cond_t cond, reg_t cmp_reg, regable against) {
    if (!str_eq_lit(context->cur_token.id, "eret"))
        return false;

    reg_t ret = *context->symbol->rets.begin;
    ret.reg_type = RET;
    ret.offset = 0;
    declarator_t decl = dtype_outer(&ret.dtype);
    if (decl.tag != DK_CHECK) {
        compile_err(&context->cur_token, "expected to return check(!) type when using eret statement.\n");
    }
    
    expr_cmp(&cmp_reg, &against, cond);
    context->has_branched_ret = true;

    const int skip = context->unnamed_labels++;
    const int fail = context->unnamed_labels++;
    emit_branch_cond(cond_flip(cond), context->name, STR("lbb"), skip);
    emit_label(context->name, STR("lbb"), fail);
    emit_mov(ret, decl.amount);
    emit_branch(context->symbol->name, STR("ret"), 0);
    emit_label(context->name, STR("lbb"), skip);
    context->check_fail_fn = context->name;
    context->check_fail_label = STR("lbb");
    context->check_fail_index = fail;
    return true;
}

symbol_t *fn_call(parser_context *context) {
    const token_t *token = &context->cur_token;
    const str token_str = token->id;
    symbol_t *symbol = hashmap_symbol_t_tryfind(fn_ids, token_str);
    if (!symbol) {
        compile_err(token, "trying to use undefined function "), str_printerr(token->id);
        return symbol;
    }
    context->last_fn_call = symbol;

    bool multiline = token_str.end[0] == '\n';
    if (multiline)
        return NULL;

    list_reg_t *params = &symbol->params;
    context->reg.reg_type = PARAM;
    context->reg.offset = 0;
    read_and_check_types(context, params);

    if (context->reg.offset > 0)
        tok(context);

    str fn_name = symbol->name;

    emit_fn_call(&fn_name);

    context->reg.offset = 0;
    context->reg.reg_type = RET;

    if (symbol->ret_airity == 1) {
        reg_t *return_reg = &symbol->rets.begin[0];
        context->reg.dtype = return_reg->dtype;

        size_t return_size = dtype_size(&return_reg->dtype);
        assert(return_size <= MAX_REG_SIZE);
        context->reg.rsize = (reg_size)return_size;
    } else if (symbol->ret_airity > 1) {
        compile_err(token, "returning two values is not implemented\n");
    }

    context->calls_fn = true;
    return symbol;
}

bool decl_vars(parser_context *context) {
    const token_t *token = &context->cur_token;

    if (isupper(token->data[0]) && token->end[-1] == ':') {
        str name = token->id;
        name.end -= 1;

        tok(context);
        regable reg = read_regable(token->id, token);
        if (reg.tag != VALUE) {
            compile_err(token, "expected constant expression\n");
            return true;
        }
        
        i64 value = reg.value;
        bool ok = const_hashmap_tryadd(&const_ids, name, value);
        if (!ok) {
            compile_err(token, "redifinition of constant\n");
        }
        
        return true;
    }

    if (is_char_token(token, '[')) {
        const char *close = token->end;
        while (*close != ']' && *close != '\n' && *close != '\0')
            ++close;
        if (*close != ']' || !streq(close + 1, " ::"))
            return false;

        tok(context);
        str name = token->id;
        tok(context);
        if (!is_char_token(token, ']')) {
            compile_err(token, "closing ']' expected(stmt)\n");
        }
        if (!isupper(name.data[0])) {
            compile_err(token, "name of stack objects must start with uppercase\n");
        }

        tok(context);
        bool one_liner = context->cur_token.end[0] != '\n';
        context->reg.reg_type = SCRATCH;
        reg_t stack_reg = {.reg_type = STACK};
        dtype_wrap(&stack_reg.dtype, (declarator_t){.tag = DK_ADDR, .amount = 1});
        reg_t *reg = overwrite_id(*local_ids.cur, name, &stack_reg);

        if (one_liner) {
            target *targ = arr_target_push(&context->targets, (target){.reg = reg, .name = name});
            tok(context);
            if (expr_line(context)) { }
            else {
                symbol_t *fn = fn_call(context);
                if (fn) {
                    if (fn->ret_airity != 1) {
                        compile_err(&context->cur_token, "this function does not return exactly one value\n");
                    }
                }
            }

            if (!targ->target_assigned) {
                tok(context);
                regable src = {.tag = REG, .reg = context->reg};
                if (at_store(&context->cur_token)) {
                    do_store(&src, context);
                } else {
                    compile_err(&context->cur_token, "store statement '=[]' expected\n");
                }
            }

            arr_target_pop(&context->targets);
        } else {
            target *t = arr_target_push(&context->targets, (target){.reg = reg, .name = name});
            parse_block(context);
            if (!t->target_assigned) {
                compile_err(&context->cur_token, "this block must store\n");
            }
            arr_target_pop(&context->targets);
        }
        return true;
    }

    if (!streq(token->end, " ::"))
        return false;

    if (isupper(token->data[0])) {
        str name = token->id;
        tok(context);
        bool one_liner = context->cur_token.end[0] != '\n';
        if (one_liner) {
            reg_t nreg = {.reg_type = NREG, .offset = context->nreg_count};
            context->reg = nreg;
            tok(context);
            if (expr_line(context)) { }
            else {
                symbol_t *fn = fn_call(context);
                if (fn) {
                    if (fn->ret_airity != 1) {
                        compile_err(&context->cur_token, "this function does not return exactly one value\n");
                    }
                    reg_t ret_reg = fn->rets.begin[0];

                    nreg.rsize = ret_reg.rsize;
                    nreg.dtype = ret_reg.dtype;
                    emit_mov_reg(nreg, context->reg);
                }
            }
        }
        
        if (!resolve_comptime_default(&context->reg)
                && context->reg.dtype.base == NULL) {
            context->reg.dtype.base = error_type;
        }
        reg_t arg = {
            .reg_type = NREG, .offset = context->nreg_count,
            .rsize = context->reg.rsize,
            .dtype = context->reg.dtype,
        };

        reg_t *reg = overwrite_id(*local_ids.cur, name, &arg);

        context_add_nreg(context, &context->reg.dtype);
        if (!one_liner) {
            target *t = arr_target_push(&context->targets, (target){.reg = reg, .name = name});
            parse_block(context);
            if (!t->target_assigned) {
                compile_err(&context->cur_token, "this block must assign\n");
            }
            arr_target_pop(&context->targets);
        }
        return true;
    }
    return false;
}

bool stmt(parser_context *context) {
    const token_t *token = &context->cur_token;

    if (str_eq_lit(token->id, "struct")) {
        consume_until(context, STR("}"));
        return true;
    }
    if (stmt_ret(context)) {
        return true;
    } else if (stmt_eret(context)) {
        return true;
    } else if ((islower(token->data[0]) || token->data[0] == '_') && streq(token->end - 1, ":")) {
        stmt_label(context);
        return true;
    }

    return decl_vars(context);
}

// out_param_names: set to NULL if not needed
bool stmt_reg_assign(parser_context *context) {
    const token_t *token = &context->cur_token;
    const str *token_str = &token->id;

    char next = token_str->data[1];
    if (!streq(token_str->data, "=") || !(isupper(next) || isspace(next))) {
        return false;
    }
    target *cur_target;
    if (isspace(next) || streq(token_str->data + 1, "This")) {
        cur_target = get_current_target(context);
    } else {
        str name = *token_str;
        name.data += 1;
        reg_t *t;
        if (!find_id(&local_ids, name, &t)) {
            compile_err(token, "could not find identifier "), str_printerr(name);
            return true;
        }
        cur_target = &(target){.target_assigned = true, .reg = t};
    }
    if (!cur_target)
        return false;
    reg_t *target_reg = cur_target->reg;
    reg_t src_reg = context->reg;
    if (!cur_target->target_assigned) {
        if (src_reg.dtype.base == NULL) {
            compile_err(token, "assignment has no value to assign; expected the form '<value> ='\n");
            return true;
        } else {
            resolve_comptime_default(&src_reg);
        }
        target_reg->rsize = src_reg.rsize;
        target_reg->dtype = src_reg.dtype;
    } else {
        resolve_comptime_to(&src_reg, target_reg);
    }
    reg_typecheck(token, target_reg, &src_reg);
    emit_mov_reg(*target_reg, src_reg);
    printd("stmt:reg_assign, size %d\n", target_reg->rsize);
    cur_target->target_assigned = true;
    return true;
}

void parse(parser_context *context) {
    const token_t *token = &context->cur_token;
    context->returns_on_exit = false;
    if (directives(context)) {

    } else if (stmt(context)) {

    } else if (expr_line(context)) {

    } else if (at_store(token)) {
        regable src = {.tag = REG, .reg = context->reg};
        do_store(&src, context);
    } else if (stmt_reg_assign(context)) {

    } else if (islower(token->data[0]) || token->data[0] == '_') {
        control_flow(context);
    } else {
        compile_err(token, "unexpected token "), str_printerr(token->id);
    }
    if (token->end[0] == '\n') {
        context->reg = (reg_t){.reg_type = SCRATCH};
    }
}

void start_of_block(parser_context *context) {
    printd("\nstart of a block\n");
    arr_mini_hashset_push(&local_ids);
    arr_u8_push(&context->nreg_mark, context->nreg_count);
}

void end_of_block(parser_context *context) {
    arr_mini_hashset_pop(&local_ids);
    u8 *top = arr_u8_top(&context->nreg_mark);
    if (top) {
        context->nreg_count = *top;
        arr_u8_pop(&context->nreg_mark);
    }
    printd("end of a block\n\n");
}

void parse_block(parser_context *context) {
    const token_t *cur_token = &context->cur_token;
    const src_t *const src = context->src;
    if (cur_token->data != NULL && cur_token->eob != SOB) {
        compile_err(cur_token, "indented block expected\n");
    }

    int block_indent = -1;
    while (src->cur < src->end) {
        if (cur_token->eob == SOB) {
            start_of_block(context);
        }

        tok(context);
        if (str_len(cur_token->id) == 0) {
            return;
        }
        if (block_indent < 0) {
            block_indent = cur_token->indent;
        }
        parse(context);

        if (cur_token->eob == EOB) {
            while (arr_u8_len(&context->nreg_mark) > indent / 4u) {
                end_of_block(context);
            }
            if (indent < block_indent) {
                printd("end of a block ret\n\n");
                return;
            }
        }

        if (context->ended) {
            printd("end of a block ret\n\n");
            return;
        }
    }
}

void function(src_t *src) {
    arr_mini_hashset_init(&local_ids);

    parser_context *context = &(parser_context){
        .src = src,
        .reg = (reg_t) {.reg_type = SCRATCH, .offset = 0 },
        .symbol = NULL,
        .unnamed_labels = 1,
    };
    arr_u8_init(&context->nreg_mark);

    bool is_main = src->cur == src->start;
    if (is_main) {
        context->end_of_line = true;
        symbol_t tmp = {
            .airity = 2,
            .ret_airity = 1,
            .is_fn = true,
            .name = STR("main"),
            .is_called = true,
        };
        symbol_t *symbol = hashmap_symbol_t_overwrite(fn_ids, tmp.name, &tmp);
        context->symbol = symbol;

        list_reg_t_init(&symbol->params, &symbol_arena, symbol->airity);
        list_reg_t_init(&symbol->rets, &symbol_arena, symbol->ret_airity);
        list_reg_t_push(&symbol->rets, &(reg_t){.dtype = (dtype_t){.base = type_i32}});

        context->name = context->symbol->name;
        emit_fn(context->name);
    }

    arr_target_init(&context->targets);

    u8 label_indent = 0;
    if (!is_main) {
        tok(context);
        str_printd(context->cur_token.id);
        if (context->cur_token.data == NULL)
            return;

        label_indent = context->cur_token.indent;
        stmt_label(context);
    }

    if (dead_fn_elim && !context->symbol->is_called) {
        skip_function(src);
        return;
    }

    if (!is_main && context->symbol->is_fn && indent <= label_indent) {
        compile_err(&context->cur_token, "function definition has no body: "), str_printerr(context->symbol->name);
        return;
    }

    context->indent = indent;
    printd(CSI_GREEN"\n--- start of label: ");
    str_printd(context->name);
    printd(CSI_RESET);
    TIMER_LABEL_STR(context->name);

    TIMER_START(parse_while);
    parse_block(context);
    TIMER_END(parse_while);

    TIMER_START(parse_emit);
    if (str_len(context->name) == 0)
        return;
    if (!context->symbol->is_fn)
        return;
    if (context->has_branched_ret) {
        emit_label(context->name, STR("ret"), 0);
    }

    if (do_airity_check && !context->returns_on_exit) {
        if (context->symbol->ret_airity != 0) {
            compile_err(&context->cur_token, "expected to return %d value(s)\n", context->symbol->ret_airity);
        }
    }
    stack_report(context);
    stack_diagram(context, DIAGRAM_SCALE_AUTO);
    emit_fn_prologue_epilogue(context);
    emit_ret();
    printd("end of fn\n");
    TIMER_END(parse_emit);
}

// { Branches }

bool control_flow(parser_context *context) {
    const token_t *token = &context->cur_token;

    if (streq(token->end - 2, "->")) {
        str label = {.data = token->data, .end = token->end - 2};
        emit_branch(context->symbol->name, label, 0);
    } else if (isalnum(token->end[-1]) || token->end[-1] == '_') {
        fn_call(context);
    } else {
        compile_err(token, "trying to reference undefined label\n");
        return false;
    }
    return true;
}

enum cond cond_flip(enum cond cond) {
    if (cond % 2 == 0)
        return cond + 1;
    else
        return cond - 1;
}

bool cond_eval(cond_t cond, i64 lhs, i64 rhs) {
    switch (cond) {
    case COND_EQ:
        return lhs == rhs;
    case COND_NE:
        return lhs != rhs;
    case COND_GE:
        return lhs >= rhs;
    case COND_LT:
        return lhs < rhs;
    case COND_GT:
        return lhs > rhs;
    case COND_LE:
        return lhs <= rhs;
    case COND_HS:
        return (u64)lhs >= (u64)rhs;
    case COND_LO:
        return (u64)lhs < (u64)rhs;
    case COND_HI:
        return (u64)lhs > (u64)rhs;
    case COND_LS:
        return (u64)lhs <= (u64)rhs;
    case COND_AL:
        return true;
    case COND_NV:
        return false;
    case COND_MI:
    case COND_PL:
    case COND_VS:
    case COND_VC:
        break;
    }
    unreachable;
}

void named_bcond(parser_context *context, cond_t cond) {
    // TODO considering removing named branch other that break-> and loop->
    token_t jump_target = context->cur_token;
    if (!streq(jump_target.end - 2, "->")) {
        compile_err(&jump_target, "-> expected at the end of a conditional branch");
    }
    jump_target.end -= 2;
    context->check_fail_fn = context->name;
    context->check_fail_label = jump_target.id;
    context->check_fail_index = 0;
    emit_branch_cond(cond, context->name, jump_target.id, 0);
}

void anonymous_bcond_block(parser_context *context) {
    tok(context);

    bool one_liner = context->cur_token.end[0] != '\n';
    if (one_liner) {
        do {
            tok(context);
            if (stmt_ret(context)) {

            } else if (expr_line(context)) {

            } else if (fn_call(context)) {

            } else {
                compile_err(&context->cur_token, "a line of expression expected as this line does not end with newline\n");
                break;
            }
        } while (!context->end_of_line);
    } else {
        parse_block(context);
    }
}

void anonymous_bcond(parser_context *context, cond_t cond) {
    str name = STR("lbb");
    int index = context->unnamed_labels++;
    emit_branch_cond(cond, context->name, name, index);

    anonymous_bcond_block(context);

    emit_label(context->name, name, index);
}

void compare_branch(parser_context *context, cond_t cond, const regable *restrict lhs,
                    const regable *restrict rhs, const token_t *lhs_token, const token_t *rhs_token) {
    enum { FOLD_NONE, FOLD_SKIP, FOLD_TAKEN, } fold = FOLD_NONE;
    bool fold_taken = false;
    if (lhs->tag == VALUE) {
        if (rhs->tag == VALUE) {
            fold_taken = cond_eval(cond, lhs->value, rhs->value);
            fold = FOLD_SKIP + fold_taken;
        } else {
            compile_err(lhs_token, "a register is expected for the left hand side of the operator\n");
        }
    }

    if (fold == FOLD_NONE) {
        if (rhs->tag == VALUE)
            emit_cmp(lhs->reg, rhs->value);
        else if (rhs->tag == REG)
            emit_cmp_reg(lhs->reg, rhs->reg, cond);
        else unreachable;
    }

    if (is_id(rhs_token->end[1])) {
        switch (fold) {
        case FOLD_NONE:
            tok(context);
            named_bcond(context, cond);
            break;
        case FOLD_TAKEN:
        case FOLD_SKIP:
            compile_err(rhs_token, "not implemented when folded\n");
            break;
        }
    } else if (streq(rhs_token->end + 1, "->")) {
        cond = cond_flip(cond);
        switch (fold) {
        case FOLD_NONE:
            anonymous_bcond(context, cond);
            break;
        case FOLD_TAKEN:
            anonymous_bcond_block(context);
            break;
        case FOLD_SKIP:
            tok(context);
            consume_line_or_block(context);
            break;
        }
    } else if (context->reg.reg_type == PARAM) {
        switch (fold) {
        case FOLD_NONE:
            emit_cond_set(context->reg, cond);
            break;
        case FOLD_TAKEN:
        case FOLD_SKIP:
            emit_mov(context->reg, fold_taken);
            break;
        }
    }
}

// [ Meta ]

void import_label(parser_context* context) {
    token_t *t = &context->cur_token;
    if (!is_label_name(t->id))
        return;

    if (streq(t->end - 1, ":")) {
        symbol_t *symbol = label_meta(context, NULL);
        context->symbol = symbol;
    } else if (t->end[0] == ' ') {
        symbol_t *entry = hashmap_symbol_t_tryfind(fn_ids, t->id);
        if (entry) {
            entry->is_called = true;
            return;
        }
        symbol_t placeholder = {
            .name = t->id,
            .is_called = true,
            .is_placeholder = true,
        };
        hashmap_symbol_t_tryadd(fn_ids, t->id, &placeholder);
    }
}

bool resolve_compile_all(const token_t *token, const char *cur_filename, char *resolved, size_t resolved_size) {
    char filename_cstr[256];
    if (!str_to_cstr(token->id, filename_cstr, sizeof filename_cstr)) {
        compile_err(token, "filename was too long\n");
        return false;
    }
    const char *slash = strrchr(cur_filename, '/');
    if (filename_cstr[0] != '/' && slash != NULL) {
        size_t dir_len = (size_t)(slash - cur_filename) + 1;
        int n = snprintf(resolved, resolved_size, "%.*s%s", (int)dir_len, cur_filename, filename_cstr);
        if (n < 0 || (size_t)n >= resolved_size) {
            compile_err(token, "resolved filename was too long\n");
            return false;
        }
    } else {
        strncpy(resolved, filename_cstr, resolved_size);
        resolved[resolved_size - 1] = '\0';
    }
    return true;
}

src_t read_source(const char *source_name);

void import_all_from(src_t src) {
    u16 prev_lineno = lineno;
    lineno = 1;
    printd("import start\n");
    src_t *srcp = &src;
    arr_mini_hashset_init(&local_ids);
    symbol_t global = {.name = STR(src.filename)};
    global.name.end -= strlen(".al");
    parser_context context = { .src = srcp, .symbol = &global };
    while (srcp->cur < srcp->end) {
        tok(&context);
        token_t *t = &context.cur_token;
        if (str_len(t->id) == 0)
            continue;

        if (str_eq_lit(t->id, "#"NO_IMPORT_ALL_SELF)) {
            import_all = false;
            break;
        }

        if (str_eq_lit(t->id, "#compile_all")) {
            tok(&context);
            char resolved[FILENAME_MAX];
            if (resolve_compile_all(t, srcp->filename, resolved, sizeof resolved))
                import_all_from(read_source(resolved));
            continue;
        }

        if (stmt_struct_decl(&context))
            continue;

        import_label(&context);
    }
    lineno = prev_lineno;
    indent = 0;
    eof = false;
    printd("import end\n");
}

src_t read_source(const char *source_name) {
    TIMER_START(clock_read_source);
    FILE *source_file = fopen(source_name, "r");
    if (source_file == NULL) {
        fprintf(stderr, "error: could not open file %s\n", source_name);
        exit(EXIT_FAILURE);
    }

    fseek(source_file, 0, SEEK_END);
    size_t source_len = (size_t)ftell(source_file);
    rewind(source_file);

    char *source_start = malloc(source_len + 1);
    if (!source_start)
        malloc_failed();
    memset(source_start, 0, source_len + 1);

    size_t bytes_read = fread(source_start, sizeof (char), source_len, source_file);
    if (bytes_read > source_len) {
        fprintf(stderr, "error: buffer overflow. expected %zd bytes but read %zd bytes\n", source_len, bytes_read);
        exit(EXIT_FAILURE);
    }

    fclose(source_file);
    TIMER_END(clock_read_source);

    src_t src = (src_t){ .cur = source_start, .start = source_start, .end = source_start + bytes_read };
    strncpy(src.filename, source_name, sizeof src.filename);
    return src;
}

void compile(src_t src) {
    while (src.cur < src.end) {
        emit_context_t emit_ctx = {0};
        emit_fn_begin(&emit_ctx);
        function(&src);
        emit_fn_end(&emit_ctx);
    }
}

void skip_function(src_t *src) {
    printd("start skip\n");
    parser_context *context = &(parser_context){
        .src = src,
        .reg = (reg_t) {.reg_type = SCRATCH, .offset = 0 },
        .symbol = NULL,
        .unnamed_labels = 1,
        .indent = indent,
    };

    while (src->cur < src->end) {
        tok(context);
        token_t *cur_token = &context->cur_token;
        if (str_len(cur_token->id) == 0) {
            continue;
        }
        directives(context);
        if (isupper(cur_token->data[0]) && cur_token->end[-1] == ':') {
            decl_vars(context);
            continue;
        }

        if (str_eq_lit(cur_token->id, "ret")) {
            if (at_block_end(context, context->start_of_line)) {
                while (!context->end_of_line && src->cur < src->end)
                    tok(context);
                break;
            }
        }

        if (context->ended) {
            printd("end of skip fn\n");
            break;
        }
    }
}

bool directives(parser_context *context) {
    const token_t *token = &context->cur_token;
    if (token->data[0] != '#')
        return false;

    str token_str = { .data = token->id.data + 1, .end = token->id.end };
    if (str_eq_lit(token_str, "declare")) {
        tok(context);
        symbol_t *symbol = label_meta(context, NULL);
        if (symbol == NULL)
            return true;
    } else if (str_eq_lit(token_str, NO_IMPORT_ALL_SELF)) {
        import_all = false;
        if (symbols_any)
            compile_err(token, "#"NO_IMPORT_ALL_SELF" has no effect: signatures already pre-registered\n");
    } else if (str_eq_lit(token_str, "compile_all")) {
        tok(context);
        char resolved[FILENAME_MAX];
        if (!resolve_compile_all(&context->cur_token, context->src->filename, resolved, sizeof resolved))
            return true;
        src_t src = read_source(resolved);
        u16 tmp_lineno = lineno;
        lineno = 1;
        skip_function(&src);
        compile(src);
        lineno = tmp_lineno;
    } else {
        compile_err(token, "unknown directive "), str_printerr(token_str);
    }
    return true;
}

int main(int argc, const char *argv[]) {
    TIMER_START(clock_full);
    if (argc == 1) {
        fprintf(stderr, "usage: alc [filename]\n");
        exit(EXIT_FAILURE);
    }

    const char *source_name = argv[1];

    TIMER_START(clock_make_output_name);
    size_t source_name_len = strlen(source_name);
    if (source_name_len < strlen(".al")) {
        fprintf(stderr, "usage: alc [filename]\n");
        exit(EXIT_FAILURE);
    }

    const char *dot = strrchr(source_name, '.');
    size_t base_len = dot ? (size_t)(dot - source_name) : source_name_len;
    size_t ext_len = strlen(output_ext);
    char *out_name = malloc(base_len + ext_len + 2);
    if (!out_name)
        malloc_failed();

    memcpy(out_name, source_name, base_len);
    size_t out_pos = base_len;
    if (ext_len > 0) {
        out_name[out_pos++] = '.';
        memcpy(out_name + out_pos, output_ext, ext_len);
        out_pos += ext_len;
    }
    out_name[out_pos] = '\0';

    TIMER_END(clock_make_output_name);
    TIMER_START(clock_make_output_fopen);
    object_file = fopen(out_name, "w");
    if (object_file == NULL) {
        fprintf(stderr, "error: failed to create file %s\n", out_name);
        exit(EXIT_FAILURE);
    }

    TIMER_END(clock_make_output_fopen);

    TIMER_START(clock_zero);
    TIMER_END(clock_zero);
    emit_init();
    register_fund_types();
    allocator_init(&symbol_arena, symbol_arena_buf, sizeof symbol_arena_buf);
    TIMER_START(clock_parse_all);

    src_t src = read_source(source_name);
    import_all_from(src);
    compile(src);

    emit_output(object_file);
    TIMER_END(clock_parse_all);

    if (has_compile_err)
        fprintf(stderr, CSI_RED"compilation failed\n"CSI_RESET);
    else if (has_compile_warning)
        fprintf(stderr, CSI_YELLOW"compilation succeeded with warnings\n"CSI_RESET);
    TIMER_END(clock_full);
    if (has_compile_err)
        return 1;
    if (has_compile_warning)
        return 2;
    return 0;
}

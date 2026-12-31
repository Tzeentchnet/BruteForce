/*
 * SPIR-V vertex shaders from NV2A vertex programs.
 *
 * The rules are those of vsh_run in vulkan_base.hlsl, which interprets any
 * program from a buffer, and of the framework's interpreter
 * (nv2a_vsh_interp.c); vsh_hlsl.c states them in full. An NV2A program has no
 * branches, so every register component is one SSA value at any point of the
 * program: moves, masks and swizzles emit nothing, and only the arithmetic is
 * left for the GPU.
 *
 * Every sum and product is NoContraction. The CPU rounds after each of them,
 * and two programs that place the same vertex must place it alike, or passes
 * that test for equal depth come apart.
 */
#include <stdlib.h>
#include <string.h>

#include "vsh_spirv.h"

enum {
    MAX_INSTRUCTIONS = 136,
    CONSTANT_ROWS = 192,
    /* opcodes */
    OP_EXTENSION = 10, OP_EXT_INST_IMPORT = 11, OP_EXT_INST = 12, OP_MEMORY_MODEL = 14,
    OP_ENTRY_POINT = 15, OP_EXECUTION_MODE = 16, OP_CAPABILITY = 17,
    OP_TYPE_VOID = 19, OP_TYPE_BOOL = 20, OP_TYPE_INT = 21, OP_TYPE_FLOAT = 22,
    OP_TYPE_VECTOR = 23, OP_TYPE_ARRAY = 28, OP_TYPE_RUNTIME_ARRAY = 29,
    OP_TYPE_STRUCT = 30, OP_TYPE_POINTER = 32, OP_TYPE_FUNCTION = 33,
    OP_CONSTANT = 43, OP_FUNCTION = 54, OP_FUNCTION_END = 56, OP_VARIABLE = 59,
    OP_LOAD = 61, OP_STORE = 62, OP_ACCESS_CHAIN = 65, OP_DECORATE = 71,
    OP_MEMBER_DECORATE = 72, OP_COMPOSITE_CONSTRUCT = 80,
    OP_COMPOSITE_EXTRACT = 81, OP_CONVERT_F_TO_S = 110, OP_BITCAST = 124,
    OP_F_NEGATE = 127, OP_I_ADD = 128, OP_F_ADD = 129, OP_F_SUB = 131,
    OP_I_MUL = 132, OP_F_MUL = 133, OP_F_DIV = 136, OP_IS_NAN = 156,
    OP_SELECT = 169, OP_I_EQUAL = 170, OP_U_LESS_THAN = 176,
    OP_F_ORD_EQUAL = 180, OP_F_ORD_LESS_THAN = 184,
    OP_F_ORD_GREATER_THAN = 186, OP_F_ORD_GREATER_THAN_EQUAL = 190,
    OP_SELECTION_MERGE = 247, OP_LABEL = 248, OP_BRANCH = 249,
    OP_BRANCH_CONDITIONAL = 250, OP_RETURN = 253,
    /* GLSL.std.450 */
    EXT_F_ABS = 4, EXT_FLOOR = 8, EXT_POW = 26, EXT_EXP2 = 29, EXT_LOG2 = 30,
    EXT_SQRT = 31, EXT_F_CLAMP = 43, EXT_N_CLAMP = 81,
    /* storage classes */
    CLASS_INPUT = 1, CLASS_UNIFORM = 2, CLASS_OUTPUT = 3,
    CLASS_STORAGE_BUFFER = 12,
    /* decorations */
    DECORATION_BLOCK = 2, DECORATION_ARRAY_STRIDE = 6, DECORATION_BUILT_IN = 11,
    DECORATION_NO_PERSPECTIVE = 13, DECORATION_NON_WRITABLE = 24,
    DECORATION_LOCATION = 30, DECORATION_BINDING = 33,
    DECORATION_DESCRIPTOR_SET = 34, DECORATION_OFFSET = 35,
    DECORATION_NO_CONTRACTION = 42,
    /* built-ins */
    BUILT_IN_POSITION = 0, BUILT_IN_CLIP_DISTANCE = 3,
    BUILT_IN_GLOBAL_INVOCATION_ID = 28, BUILT_IN_VERTEX_INDEX = 42
};

#define FLOAT_ONE 0x3F800000u
#define FLOAT_INFINITY 0x7F800000u
#define FLOAT_MINUS_INFINITY 0xFF800000u

typedef struct Words {
    uint32_t *data;
    size_t count;
    size_t capacity;
} Words;

/* A module is written in three parts that are joined at the end: decorations
 * come before the types and constants they may name, and those before code. */
typedef struct Emitter {
    Words decorations;
    Words globals;
    Words code;
    uint32_t next_id;
    int failed;
    uint32_t extended;
    uint32_t type_void, type_bool, type_float, type_uint, type_int, type_float4;
    uint32_t pointer_uniform4, pointer_storage4;
    uint32_t uniforms, storage;
    struct { uint32_t type, bits, id; } constants[512];
    unsigned constant_count;
    uint32_t constant_rows[CONSTANT_ROWS][4];
    uint32_t input_rows[16][4];
    uint32_t uniform_rows[8][5];        /* row + 1, then its components */
    uint32_t vertex;                    /* the vertex index */
    uint32_t program_rows;              /* rows before the constants */
    uint32_t input_mask;
} Emitter;

static uint32_t field(const uint32_t *instruction, unsigned word, unsigned low,
                      unsigned width)
{
    return (instruction[word] >> low) & ((1u << width) - 1u);
}

static unsigned bit_count(uint32_t value)
{
    unsigned count = 0;
    for (; value; value &= value - 1)
        ++count;
    return count;
}

static void append(Emitter *e, Words *words, const uint32_t *data, size_t count)
{
    if (e->failed)
        return;
    if (words->count + count > words->capacity) {
        size_t capacity = words->capacity ? words->capacity * 2 : 1024;
        uint32_t *grown;
        while (capacity < words->count + count)
            capacity *= 2;
        grown = realloc(words->data, capacity * sizeof *grown);
        if (!grown) {
            e->failed = 1;
            return;
        }
        words->data = grown;
        words->capacity = capacity;
    }
    memcpy(words->data + words->count, data, count * sizeof *data);
    words->count += count;
}

static void emit(Emitter *e, Words *words, uint32_t opcode,
                 const uint32_t *operands, size_t count)
{
    uint32_t head = (uint32_t)(count + 1) << 16 | opcode;
    append(e, words, &head, 1);
    append(e, words, operands, count);
}

#define EMIT(e, words, opcode, ...) do { \
        const uint32_t operands_[] = { __VA_ARGS__ }; \
        emit(e, words, opcode, operands_, sizeof operands_ / sizeof *operands_); \
    } while (0)

static uint32_t new_id(Emitter *e)
{
    return e->next_id++;
}

static void decorate(Emitter *e, uint32_t id, uint32_t decoration)
{
    EMIT(e, &e->decorations, OP_DECORATE, id, decoration);
}

static void decorate_value(Emitter *e, uint32_t id, uint32_t decoration,
                           uint32_t value)
{
    EMIT(e, &e->decorations, OP_DECORATE, id, decoration, value);
}

static uint32_t constant(Emitter *e, uint32_t type, uint32_t bits)
{
    uint32_t id;
    unsigned i;
    for (i = 0; i < e->constant_count; ++i)
        if (e->constants[i].type == type && e->constants[i].bits == bits)
            return e->constants[i].id;
    id = new_id(e);
    EMIT(e, &e->globals, OP_CONSTANT, type, id, bits);
    if (e->constant_count < sizeof e->constants / sizeof e->constants[0]) {
        e->constants[e->constant_count].type = type;
        e->constants[e->constant_count].bits = bits;
        e->constants[e->constant_count++].id = id;
    }
    return id;
}

static uint32_t real(Emitter *e, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return constant(e, e->type_float, bits);
}

static uint32_t binary(Emitter *e, uint32_t opcode, uint32_t type, uint32_t a,
                       uint32_t b)
{
    uint32_t id = new_id(e);
    EMIT(e, &e->code, opcode, type, id, a, b);
    return id;
}

static uint32_t unary(Emitter *e, uint32_t opcode, uint32_t type, uint32_t a)
{
    uint32_t id = new_id(e);
    EMIT(e, &e->code, opcode, type, id, a);
    return id;
}

/* A sum, difference or product that the driver may not fuse with another. */
static uint32_t arithmetic(Emitter *e, uint32_t opcode, uint32_t a, uint32_t b)
{
    uint32_t id = binary(e, opcode, e->type_float, a, b);
    decorate(e, id, DECORATION_NO_CONTRACTION);
    return id;
}

static uint32_t add(Emitter *e, uint32_t a, uint32_t b)
{
    return arithmetic(e, OP_F_ADD, a, b);
}

static uint32_t subtract(Emitter *e, uint32_t a, uint32_t b)
{
    return arithmetic(e, OP_F_SUB, a, b);
}

static uint32_t multiply(Emitter *e, uint32_t a, uint32_t b)
{
    return arithmetic(e, OP_F_MUL, a, b);
}

static uint32_t negate(Emitter *e, uint32_t a)
{
    return unary(e, OP_F_NEGATE, e->type_float, a);
}

static uint32_t reciprocal(Emitter *e, uint32_t a)
{
    return binary(e, OP_F_DIV, e->type_float, real(e, 1.0f), a);
}

static uint32_t compare(Emitter *e, uint32_t opcode, uint32_t a, uint32_t b)
{
    return binary(e, opcode, e->type_bool, a, b);
}

static uint32_t choose(Emitter *e, uint32_t condition, uint32_t a, uint32_t b)
{
    uint32_t id = new_id(e);
    EMIT(e, &e->code, OP_SELECT, e->type_float, id, condition, a, b);
    return id;
}

static uint32_t call(Emitter *e, uint32_t function, uint32_t a)
{
    uint32_t id = new_id(e);
    EMIT(e, &e->code, OP_EXT_INST, e->type_float, id, e->extended, function, a);
    return id;
}

static uint32_t clamp_to(Emitter *e, uint32_t function, uint32_t a, float low,
                         float high)
{
    uint32_t minimum = real(e, low), maximum = real(e, high);
    uint32_t id = new_id(e);
    EMIT(e, &e->code, OP_EXT_INST, e->type_float, id, e->extended, function, a,
         minimum, maximum);
    return id;
}

/* Loads the float4 a pointer names and takes it apart. */
static void load_row(Emitter *e, uint32_t pointer, uint32_t row[4])
{
    uint32_t vector = unary(e, OP_LOAD, e->type_float4, pointer);
    uint32_t i;
    for (i = 0; i < 4; ++i) {
        row[i] = new_id(e);
        EMIT(e, &e->code, OP_COMPOSITE_EXTRACT, e->type_float, row[i], vector, i);
    }
}

static uint32_t row_pointer(Emitter *e, uint32_t type, uint32_t buffer,
                            uint32_t index)
{
    uint32_t zero = constant(e, e->type_uint, 0);
    uint32_t id = new_id(e);
    EMIT(e, &e->code, OP_ACCESS_CHAIN, type, id, buffer, zero, index);
    return id;
}

/* One component of a float4 of the draw's uniforms. */
static uint32_t uniform(Emitter *e, uint32_t row, unsigned component)
{
    unsigned i;
    for (i = 0; i < sizeof e->uniform_rows / sizeof e->uniform_rows[0]; ++i) {
        if (e->uniform_rows[i][0] == row + 1)
            return e->uniform_rows[i][component + 1];
        if (!e->uniform_rows[i][0]) {
            e->uniform_rows[i][0] = row + 1;
            load_row(e, row_pointer(e, e->pointer_uniform4, e->uniforms,
                                    constant(e, e->type_uint, row)),
                     &e->uniform_rows[i][1]);
            return e->uniform_rows[i][component + 1];
        }
    }
    e->failed = 1;
    return 0;
}

static void load_storage(Emitter *e, uint32_t index, uint32_t row[4])
{
    load_row(e, row_pointer(e, e->pointer_storage4, e->storage, index), row);
}

/* c[index], plus a0 when `address` is given. Outside c[0..191] reads c[0]. */
static void load_constant(Emitter *e, uint32_t index, uint32_t address,
                          uint32_t row[4])
{
    uint32_t sum, inside, chosen;
    if (!address) {
        if (index >= CONSTANT_ROWS)
            index = 0;
        if (!e->constant_rows[index][0])
            load_storage(e, constant(e, e->type_uint, e->program_rows + index),
                         e->constant_rows[index]);
        memcpy(row, e->constant_rows[index], 4 * sizeof *row);
        return;
    }
    sum = binary(e, OP_I_ADD, e->type_uint, constant(e, e->type_uint, index), address);
    inside = compare(e, OP_U_LESS_THAN, sum,
                     constant(e, e->type_uint, CONSTANT_ROWS));
    chosen = new_id(e);
    EMIT(e, &e->code, OP_SELECT, e->type_uint, chosen, inside, sum,
         constant(e, e->type_uint, 0));
    load_storage(e, binary(e, OP_I_ADD, e->type_uint, chosen,
                           constant(e, e->type_uint, e->program_rows)), row);
}

static void load_input(Emitter *e, uint32_t index, uint32_t row[4])
{
    if (!e->input_rows[index][0]) {
        uint32_t before = bit_count(e->input_mask & ((1u << index) - 1u));
        uint32_t offset = binary(
            e, OP_I_MUL, e->type_uint, e->vertex,
            constant(e, e->type_uint, bit_count(e->input_mask)));
        load_storage(e, binary(e, OP_I_ADD, e->type_uint, offset,
                               constant(e, e->type_uint,
                                        e->program_rows + CONSTANT_ROWS + before)),
                     e->input_rows[index]);
    }
    memcpy(row, e->input_rows[index], 4 * sizeof *row);
}

/* Operand A, B or C, with its swizzle and sign. Register 12 is oPos. */
static void read_source(Emitter *e, const uint32_t *instruction, unsigned which,
                        uint32_t registers[13][4], uint32_t address,
                        uint32_t value[4])
{
    uint32_t negative, swizzle, kind, index;
    uint32_t row[4];
    unsigned i;

    if (which == 0) {
        negative = field(instruction, 1, 8, 1);
        swizzle = field(instruction, 1, 0, 8);
        kind = field(instruction, 2, 26, 2);
        index = field(instruction, 2, 28, 4);
    } else if (which == 1) {
        negative = field(instruction, 2, 25, 1);
        swizzle = field(instruction, 2, 17, 8);
        kind = field(instruction, 2, 11, 2);
        index = field(instruction, 2, 13, 4);
    } else {
        negative = field(instruction, 2, 10, 1);
        swizzle = field(instruction, 2, 2, 8);
        kind = field(instruction, 3, 28, 2);
        index = field(instruction, 2, 0, 2) << 2 | field(instruction, 3, 30, 2);
    }
    if (kind == 1)
        memcpy(row, registers[index <= 12 ? index : 0], sizeof row);
    else if (kind == 2)
        load_input(e, field(instruction, 1, 9, 4), row);
    else
        load_constant(e, field(instruction, 1, 13, 8),
                      field(instruction, 3, 1, 1) ? address : 0, row);
    for (i = 0; i < 4; ++i)
        value[i] = row[(swizzle >> (6 - 2 * i)) & 3];
    if (negative)
        for (i = 0; i < 4; ++i)
            value[i] = negate(e, value[i]);
}

static void splat(uint32_t value[4], uint32_t component)
{
    value[0] = value[1] = value[2] = value[3] = component;
}

static void run_mac(Emitter *e, uint32_t operation, const uint32_t a[4],
                    const uint32_t b[4], const uint32_t c[4], uint32_t result[4])
{
    uint32_t sum;
    unsigned i;

    memcpy(result, a, 4 * sizeof *result);
    switch (operation) {
    case 2:                                                     /* mul */
        for (i = 0; i < 4; ++i)
            result[i] = multiply(e, a[i], b[i]);
        break;
    case 3:                                                     /* add */
        for (i = 0; i < 4; ++i)
            result[i] = add(e, a[i], c[i]);
        break;
    case 4:                                                     /* mad */
        for (i = 0; i < 4; ++i)
            result[i] = add(e, multiply(e, a[i], b[i]), c[i]);
        break;
    case 5:                                                     /* dp3 */
    case 6:                                                     /* dph */
    case 7:                                                     /* dp4 */
        sum = add(e, multiply(e, a[0], b[0]), multiply(e, a[1], b[1]));
        sum = add(e, sum, multiply(e, a[2], b[2]));
        if (operation == 6)
            sum = add(e, sum, b[3]);
        if (operation == 7)
            sum = add(e, sum, multiply(e, a[3], b[3]));
        splat(result, sum);
        break;
    case 8:                                                     /* dst */
        result[0] = real(e, 1.0f);
        result[1] = multiply(e, a[1], b[1]);
        result[3] = b[3];
        break;
    case 9:                                                     /* min */
        for (i = 0; i < 4; ++i)
            result[i] = choose(e, compare(e, OP_F_ORD_LESS_THAN, a[i], b[i]),
                               a[i], b[i]);
        break;
    case 10:                                                    /* max */
        for (i = 0; i < 4; ++i)
            result[i] = choose(
                e, compare(e, OP_F_ORD_GREATER_THAN_EQUAL, a[i], b[i]), a[i], b[i]);
        break;
    case 11:                                                    /* slt */
    case 12:                                                    /* sge */
        for (i = 0; i < 4; ++i)
            result[i] = choose(
                e, compare(e, operation == 11 ? OP_F_ORD_LESS_THAN
                                              : OP_F_ORD_GREATER_THAN_EQUAL,
                           a[i], b[i]),
                real(e, 1.0f), real(e, 0.0f));
        break;
    default:                                                    /* mov, arl */
        break;
    }
}

static uint32_t clamped_reciprocal(Emitter *e, uint32_t x)
{
    const float smallest = 5.42101e-20f, largest = 1.884467e19f;
    uint32_t zero = real(e, 0.0f);
    uint32_t value = reciprocal(e, x);
    uint32_t limit = choose(e, compare(e, OP_F_ORD_LESS_THAN, value, zero),
                            real(e, -smallest), real(e, smallest));
    value = choose(e, compare(e, OP_F_ORD_LESS_THAN, call(e, EXT_F_ABS, value),
                              real(e, smallest)), limit, value);
    limit = choose(e, compare(e, OP_F_ORD_LESS_THAN, value, zero),
                   real(e, -largest), real(e, largest));
    return choose(e, compare(e, OP_F_ORD_GREATER_THAN, call(e, EXT_F_ABS, value),
                             real(e, largest)), limit, value);
}

static void run_lit(Emitter *e, const uint32_t c[4], uint32_t result[4])
{
    uint32_t zero = real(e, 0.0f), one = real(e, 1.0f);
    uint32_t lit = compare(e, OP_F_ORD_GREATER_THAN, c[0], zero);
    uint32_t base = choose(e, compare(e, OP_F_ORD_GREATER_THAN, c[1], zero),
                           c[1], zero);
    uint32_t power = clamp_to(e, EXT_F_CLAMP, c[3], -127.9961f, 127.9961f);
    uint32_t raised = new_id(e), at_zero;

    EMIT(e, &e->code, OP_EXT_INST, e->type_float, raised, e->extended, EXT_POW,
         base, power);
    /* 0 to a power, which Pow leaves undefined. */
    at_zero = choose(e, compare(e, OP_F_ORD_GREATER_THAN, power, zero), zero,
                     constant(e, e->type_float, FLOAT_INFINITY));
    at_zero = choose(e, compare(e, OP_F_ORD_EQUAL, power, zero), one, at_zero);
    raised = choose(e, compare(e, OP_F_ORD_EQUAL, base, zero), at_zero, raised);
    result[0] = result[3] = one;
    result[1] = choose(e, lit, c[0], zero);
    result[2] = choose(e, lit, raised, zero);
}

static void run_ilu(Emitter *e, uint32_t operation, const uint32_t c[4],
                    uint32_t result[4])
{
    uint32_t x = c[0], whole, magnitude, none, infinity;

    memcpy(result, c, 4 * sizeof *result);
    switch (operation) {
    case 2:                                                     /* rcp */
        splat(result, choose(e, compare(e, OP_F_ORD_EQUAL, x, real(e, 0.0f)),
                             constant(e, e->type_float, FLOAT_INFINITY),
                             reciprocal(e, x)));
        break;
    case 3:                                                     /* rcc */
        splat(result, clamped_reciprocal(e, x));
        break;
    case 4:                                                     /* rsq */
        splat(result, reciprocal(e, call(e, EXT_SQRT, call(e, EXT_F_ABS, x))));
        break;
    case 5:                                                     /* exp */
        whole = call(e, EXT_FLOOR, x);
        result[0] = call(e, EXT_EXP2, whole);
        result[1] = subtract(e, x, whole);
        result[2] = call(e, EXT_EXP2, x);
        result[3] = real(e, 1.0f);
        break;
    case 6:                                                     /* log */
        magnitude = call(e, EXT_F_ABS, x);
        none = compare(e, OP_F_ORD_EQUAL, magnitude, real(e, 0.0f));
        infinity = constant(e, e->type_float, FLOAT_MINUS_INFINITY);
        result[2] = call(e, EXT_LOG2, magnitude);
        whole = call(e, EXT_FLOOR, result[2]);
        result[1] = binary(e, OP_F_DIV, e->type_float, magnitude,
                           call(e, EXT_EXP2, whole));
        result[0] = choose(e, none, infinity, whole);
        result[1] = choose(e, none, real(e, 1.0f), result[1]);
        result[2] = choose(e, none, infinity, result[2]);
        result[3] = real(e, 1.0f);
        break;
    case 7:                                                     /* lit */
        run_lit(e, c, result);
        break;
    default:                                                    /* mov */
        break;
    }
}

/* The mask has x in bit 3 and w in bit 0. */
static void write_masked(uint32_t destination[4], const uint32_t value[4],
                         uint32_t mask)
{
    unsigned i;
    for (i = 0; i < 4; ++i)
        if (mask & (8u >> i))
            destination[i] = value[i];
}

static uint32_t fog_factor(Emitter *e, const GpuVshSpirvLayout *layout,
                           uint32_t mode, uint32_t depth)
{
    uint32_t bias, scale, value;

    if (!mode)
        return real(e, 1.0f);
    bias = uniform(e, layout->fog, 0);
    scale = uniform(e, layout->fog, 1);
    if (mode == 0x800 || mode == 0x802) {
        value = multiply(e, multiply(e, depth, scale), real(e, 16.0f));
        value = add(e, bias, call(e, EXT_EXP2, value));
        value = subtract(e, value, real(e, 1.5f));
    } else if (mode == 0x801 || mode == 0x803) {
        value = multiply(e, negate(e, depth), depth);
        value = multiply(e, multiply(e, value, scale), scale);
        value = call(e, EXT_EXP2, multiply(e, value, real(e, 32.0f)));
        value = subtract(e, add(e, bias, value), real(e, 1.5f));
    } else {
        value = add(e, bias, multiply(e, depth, scale));
        value = subtract(e, value, real(e, 1.0f));
    }
    if (mode >= 0x802 && mode <= 0x804)
        value = call(e, EXT_F_ABS, value);
    value = choose(e, unary(e, OP_IS_NAN, e->type_bool, value), real(e, 1.0f),
                   value);
    return clamp_to(e, EXT_N_CLAMP, value, 0.0f, 1.0f);
}

static uint32_t new_type(Emitter *e, uint32_t opcode, const uint32_t *operands,
                         size_t count)
{
    uint32_t words[4];
    words[0] = new_id(e);
    memcpy(words + 1, operands, count * sizeof *operands);
    emit(e, &e->globals, opcode, words, count + 1);
    return words[0];
}

#define NEW_TYPE(e, opcode, ...) \
    new_type(e, opcode, (const uint32_t[]){ __VA_ARGS__ }, \
             sizeof((const uint32_t[]){ __VA_ARGS__ }) / sizeof(uint32_t))

static uint32_t new_variable(Emitter *e, uint32_t pointer, uint32_t storage)
{
    uint32_t id = new_id(e);
    EMIT(e, &e->globals, OP_VARIABLE, pointer, id, storage);
    return id;
}

/* A buffer of float4s: `rows` of them, or as many as are bound when 0. */
static uint32_t new_buffer(Emitter *e, uint32_t storage, uint32_t binding,
                           uint32_t rows, int read_only)
{
    uint32_t array = rows
        ? NEW_TYPE(e, OP_TYPE_ARRAY, e->type_float4,
                   constant(e, e->type_uint, rows))
        : NEW_TYPE(e, OP_TYPE_RUNTIME_ARRAY, e->type_float4);
    uint32_t block = NEW_TYPE(e, OP_TYPE_STRUCT, array);
    uint32_t variable = new_variable(
        e, NEW_TYPE(e, OP_TYPE_POINTER, storage, block), storage);

    decorate_value(e, array, DECORATION_ARRAY_STRIDE, 16);
    decorate(e, block, DECORATION_BLOCK);
    EMIT(e, &e->decorations, OP_MEMBER_DECORATE, block, 0, DECORATION_OFFSET, 0);
    if (read_only)
        EMIT(e, &e->decorations, OP_MEMBER_DECORATE, block, 0,
             DECORATION_NON_WRITABLE);
    decorate_value(e, variable, DECORATION_DESCRIPTOR_SET, 0);
    decorate_value(e, variable, DECORATION_BINDING, binding);
    return variable;
}

static uint32_t vector4(Emitter *e, const uint32_t components[4])
{
    uint32_t id = new_id(e);
    EMIT(e, &e->code, OP_COMPOSITE_CONSTRUCT, e->type_float4, id, components[0],
         components[1], components[2], components[3]);
    return id;
}

uint32_t *gpu_vsh_spirv(const GpuVshSpirvProgram *program,
                        const GpuVshSpirvLayout *layout, size_t *word_count)
{
    enum { VARYINGS = 7 };              /* d0, d1, fog, tc0 to tc3 */
    static const unsigned texture_outputs[4] = { 9, 10, 11, 12 };
    Emitter *e;
    uint32_t registers[13][4], outputs[13][4], varyings[8][4];
    uint32_t zero, one, address, function_type, pointer, main_id, end_label = 0;
    uint32_t vertex_input, position_output = 0, clip_output = 0;
    uint32_t clip_type = 0, group_type = 0;
    uint32_t varying_outputs[VARYINGS] = { 0 }, store = 0;
    uint32_t w, x, y, z, clip[2], clip_value;
    uint32_t *module = NULL;
    Words header = { 0 }, interface = { 0 };
    unsigned i, slot;

    if (!program->count || program->count > MAX_INSTRUCTIONS)
        return NULL;
    e = calloc(1, sizeof *e);
    if (!e)
        return NULL;
    e->next_id = 1;
    e->program_rows = program->count;
    e->input_mask = program->input_mask;
    e->extended = new_id(e);
    main_id = new_id(e);
    e->type_void = new_id(e);
    EMIT(e, &e->globals, OP_TYPE_VOID, e->type_void);
    e->type_bool = new_id(e);
    EMIT(e, &e->globals, OP_TYPE_BOOL, e->type_bool);
    function_type = NEW_TYPE(e, OP_TYPE_FUNCTION, e->type_void);
    e->type_float = NEW_TYPE(e, OP_TYPE_FLOAT, 32);
    e->type_uint = NEW_TYPE(e, OP_TYPE_INT, 32, 0);
    e->type_int = NEW_TYPE(e, OP_TYPE_INT, 32, 1);
    e->type_float4 = NEW_TYPE(e, OP_TYPE_VECTOR, e->type_float, 4);
    e->pointer_uniform4 = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_UNIFORM, e->type_float4);
    e->pointer_storage4 = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_STORAGE_BUFFER,
                                   e->type_float4);
    e->uniforms = new_buffer(e, CLASS_UNIFORM, 8, layout->size, 0);
    e->storage = new_buffer(e, CLASS_STORAGE_BUFFER, 13, 0, 1);
    if (program->verify) {
        group_type = NEW_TYPE(e, OP_TYPE_VECTOR, e->type_uint, 3);
        pointer = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_INPUT, group_type);
        vertex_input = new_variable(e, pointer, CLASS_INPUT);
        decorate_value(e, vertex_input, DECORATION_BUILT_IN,
                       BUILT_IN_GLOBAL_INVOCATION_ID);
        store = new_buffer(e, CLASS_STORAGE_BUFFER, 14, 0, 0);
    } else {
        uint32_t pointer4 = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_OUTPUT, e->type_float4);
        uint32_t pointer1 = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_OUTPUT, e->type_float);
        pointer = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_INPUT, e->type_uint);
        vertex_input = new_variable(e, pointer, CLASS_INPUT);
        decorate_value(e, vertex_input, DECORATION_BUILT_IN, BUILT_IN_VERTEX_INDEX);
        position_output = new_variable(e, pointer4, CLASS_OUTPUT);
        decorate_value(e, position_output, DECORATION_BUILT_IN, BUILT_IN_POSITION);
        clip_type = NEW_TYPE(e, OP_TYPE_ARRAY, e->type_float,
                             constant(e, e->type_uint, 2));
        pointer = NEW_TYPE(e, OP_TYPE_POINTER, CLASS_OUTPUT, clip_type);
        clip_output = new_variable(e, pointer, CLASS_OUTPUT);
        decorate_value(e, clip_output, DECORATION_BUILT_IN, BUILT_IN_CLIP_DISTANCE);
        for (i = 0; i < VARYINGS; ++i) {
            varying_outputs[i] = new_variable(e, i == 2 ? pointer1 : pointer4,
                                              CLASS_OUTPUT);
            decorate_value(e, varying_outputs[i], DECORATION_LOCATION, i);
            if (i < 3)
                decorate(e, varying_outputs[i], DECORATION_NO_PERSPECTIVE);
        }
    }

    EMIT(e, &e->code, OP_FUNCTION, e->type_void, main_id, 0, function_type);
    EMIT(e, &e->code, OP_LABEL, new_id(e));
    if (program->verify) {              /* the last group runs past the end */
        uint32_t body = new_id(e), group = unary(e, OP_LOAD, group_type, vertex_input);
        uint32_t count, inside;
        end_label = new_id(e);
        e->vertex = new_id(e);
        EMIT(e, &e->code, OP_COMPOSITE_EXTRACT, e->type_uint, e->vertex, group, 0);
        count = unary(e, OP_BITCAST, e->type_uint, uniform(e, layout->verify, 0));
        inside = compare(e, OP_U_LESS_THAN, e->vertex, count);
        EMIT(e, &e->code, OP_SELECTION_MERGE, end_label, 0);
        EMIT(e, &e->code, OP_BRANCH_CONDITIONAL, inside, body, end_label);
        EMIT(e, &e->code, OP_LABEL, body);
    } else {
        e->vertex = unary(e, OP_LOAD, e->type_uint, vertex_input);
    }

    zero = real(e, 0.0f);
    one = real(e, 1.0f);
    address = constant(e, e->type_uint, 0);
    for (i = 0; i < 13; ++i) {
        splat(registers[i], zero);
        splat(outputs[i], zero);
        if (i != 5)                     /* oFog; the others are opaque, or q = 1 */
            outputs[i][3] = one;
    }
    for (slot = 0; slot < program->count; ++slot) {
        const uint32_t *instruction = program->words[slot];
        uint32_t mac = field(instruction, 1, 21, 4);
        uint32_t ilu = field(instruction, 1, 25, 3);
        uint32_t mac_mask = field(instruction, 3, 24, 4);
        uint32_t ilu_mask = field(instruction, 3, 16, 4);
        uint32_t temporary = field(instruction, 3, 20, 4);
        uint32_t output_mask = field(instruction, 3, 12, 4);
        uint32_t output = field(instruction, 3, 3, 8);
        uint32_t a[4], b[4], c[4], mac_result[4], ilu_result[4];

        splat(a, zero);
        splat(b, zero);
        splat(c, zero);
        splat(mac_result, zero);
        splat(ilu_result, zero);
        if (mac)
            read_source(e, instruction, 0, registers, address, a);
        if (mac == 2 || (mac >= 4 && mac <= 12))
            read_source(e, instruction, 1, registers, address, b);
        if (mac == 3 || mac == 4 || ilu)
            read_source(e, instruction, 2, registers, address, c);
        if (mac)
            run_mac(e, mac, a, b, c, mac_result);
        if (ilu)
            run_ilu(e, ilu, c, ilu_result);
        if (mac == 13)
            address = unary(e, OP_BITCAST, e->type_uint,
                            unary(e, OP_CONVERT_F_TO_S, e->type_int,
                                  call(e, EXT_FLOOR, add(e, a[0], real(e, 0.001f)))));
        if (mac && mac != 13 && temporary <= 12)
            write_masked(registers[temporary], mac_result, mac_mask);
        if (ilu && (mac || temporary <= 12))    /* paired, always R1 */
            write_masked(registers[mac ? 1 : temporary], ilu_result, ilu_mask);
        if (output_mask && field(instruction, 3, 11, 1)) {
            const uint32_t *value = field(instruction, 3, 2, 1) ? ilu_result : mac_result;
            if (output == 0)
                write_masked(registers[12], value, output_mask);
            else if (output <= 12)
                write_masked(outputs[output], value, output_mask);
        }
        if (field(instruction, 3, 0, 1))
            break;
    }

    /* +0 only: a w of -0 stays behind the eye. */
    w = registers[12][3];
    w = choose(e, compare(e, OP_I_EQUAL, unary(e, OP_BITCAST, e->type_uint, w),
                          constant(e, e->type_uint, 0)), one, w);
    x = multiply(e, registers[12][0], uniform(e, layout->info, 0));
    y = multiply(e, registers[12][1], uniform(e, layout->info, 1));
    z = registers[12][2];
    clip[0] = subtract(e, w, real(e, 1e-3f));
    clip[1] = choose(
        e, compare(e, OP_F_ORD_GREATER_THAN, uniform(e, layout->info, 2), real(e, 0.5f)),
        multiply(e, subtract(e, z, uniform(e, layout->info, 3)), w), one);
    x = multiply(e, multiply(e, x, uniform(e, layout->surface, 2)), real(e, 2.0f));
    x = subtract(e, x, one);
    y = multiply(e, multiply(e, y, uniform(e, layout->surface, 3)), real(e, 2.0f));
    y = subtract(e, one, y);
    z = multiply(e, subtract(e, z, uniform(e, layout->depth, 0)),
                 uniform(e, layout->depth, 1));
    varyings[0][0] = multiply(e, x, w);
    varyings[0][1] = multiply(e, y, w);
    varyings[0][2] = multiply(e, z, w);
    varyings[0][3] = w;
    for (i = 0; i < 4; ++i) {
        varyings[1][i] = clamp_to(e, EXT_N_CLAMP, outputs[3][i], 0.0f, 1.0f);
        varyings[2][i] = clamp_to(e, EXT_N_CLAMP, outputs[4][i], 0.0f, 1.0f);
        memcpy(varyings[4 + i], outputs[texture_outputs[i]], sizeof varyings[0]);
    }
    varyings[3][0] = fog_factor(e, layout, program->fog_mode, outputs[5][0]);
    varyings[3][1] = clip[0];
    varyings[3][2] = clip[1];
    varyings[3][3] = zero;

    if (program->verify) {              /* Nv2aXVsOut, eight float4s a vertex */
        uint32_t first = binary(e, OP_I_MUL, e->type_uint, e->vertex,
                                constant(e, e->type_uint, 8));
        for (i = 0; i < 8; ++i) {
            uint32_t index = binary(e, OP_I_ADD, e->type_uint, first,
                                    constant(e, e->type_uint, i));
            uint32_t value = vector4(e, varyings[i]);
            pointer = row_pointer(e, e->pointer_storage4, store, index);
            EMIT(e, &e->code, OP_STORE, pointer, value);
        }
        EMIT(e, &e->code, OP_BRANCH, end_label);
        EMIT(e, &e->code, OP_LABEL, end_label);
    } else {
        uint32_t value = vector4(e, varyings[0]);
        EMIT(e, &e->code, OP_STORE, position_output, value);
        clip_value = new_id(e);
        EMIT(e, &e->code, OP_COMPOSITE_CONSTRUCT, clip_type, clip_value, clip[0], clip[1]);
        EMIT(e, &e->code, OP_STORE, clip_output, clip_value);
        for (i = 0; i < VARYINGS; ++i) {
            value = i == 2 ? varyings[3][0] : vector4(e, varyings[i + 1]);
            EMIT(e, &e->code, OP_STORE, varying_outputs[i], value);
        }
    }
    emit(e, &e->code, OP_RETURN, NULL, 0);
    emit(e, &e->code, OP_FUNCTION_END, NULL, 0);

    EMIT(e, &header, OP_CAPABILITY, 1);                         /* Shader */
    if (!program->verify)
        EMIT(e, &header, OP_CAPABILITY, 32);                    /* ClipDistance */
    if (program->keep_signed_zero) {
        EMIT(e, &header, OP_CAPABILITY, 4466);      /* SignedZeroInfNanPreserve */
        EMIT(e, &header, OP_EXTENSION, 0x5F565053u, 0x5F52484Bu, 0x616F6C66u,
             0x6F635F74u, 0x6F72746Eu, 0x0000736Cu);    /* SPV_KHR_float_controls */
    }
    EMIT(e, &header, OP_EXT_INST_IMPORT, e->extended, 0x4C534C47u,
         0x6474732Eu, 0x3035342Eu, 0);                          /* GLSL.std.450 */
    EMIT(e, &header, OP_MEMORY_MODEL, 0, 1);                    /* logical, GLSL450 */
    {
        /* model, function, "main", then the inputs and outputs it uses */
        const uint32_t entry[] = { program->verify ? 5u : 0u, main_id, 0x6E69616Du, 0,
                                   vertex_input };
        append(e, &interface, entry, sizeof entry / sizeof *entry);
        if (!program->verify) {
            append(e, &interface, &position_output, 1);
            append(e, &interface, &clip_output, 1);
            append(e, &interface, varying_outputs, VARYINGS);
        }
        emit(e, &header, OP_ENTRY_POINT, interface.data, interface.count);
    }
    if (program->verify)                                        /* LocalSize */
        EMIT(e, &header, OP_EXECUTION_MODE, main_id, 17, 64, 1, 1);
    if (program->keep_signed_zero)
        EMIT(e, &header, OP_EXECUTION_MODE, main_id, 4461, 32);

    *word_count = 5 + header.count + e->decorations.count + e->globals.count +
                  e->code.count;
    if (!e->failed)
        module = malloc(*word_count * sizeof *module);
    if (module) {
        const Words *parts[] = { &header, &e->decorations, &e->globals, &e->code };
        size_t at = 5;
        module[0] = 0x07230203u;                                /* magic */
        module[1] = 0x00010300u;                                /* version 1.3 */
        module[2] = 0;
        module[3] = e->next_id;
        module[4] = 0;
        for (i = 0; i < 4; ++i) {
            memcpy(module + at, parts[i]->data, parts[i]->count * sizeof *module);
            at += parts[i]->count;
        }
    }
    free(header.data);
    free(interface.data);
    free(e->decorations.data);
    free(e->globals.data);
    free(e->code.data);
    free(e);
    return module;
}

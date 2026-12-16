#ifndef COACD_CDT_FLIP_STACK_H
#define COACD_CDT_FLIP_STACK_H

#include <stddef.h>

typedef struct cdt_flip_stack {
    unsigned *items;
    size_t capacity, size, peak;
} cdt_flip_stack;

static inline int cdt_flip_push(cdt_flip_stack *stack, unsigned id)
{
    if (stack->size == stack->capacity) return 0;
    stack->items[stack->size++] = id;
    if (stack->size > stack->peak) stack->peak = stack->size;
    return 1;
}

/* Caller checks size before popping. */
static inline unsigned cdt_flip_pop(cdt_flip_stack *stack)
{
    return stack->items[--stack->size];
}

#endif

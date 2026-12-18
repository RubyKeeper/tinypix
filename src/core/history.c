#include "core/history.h"

struct HistoryStack {
    gpointer       undo[HISTORY_MAX_STEPS];
    int            undo_count;
    gpointer       redo[HISTORY_MAX_STEPS];
    int            redo_count;
    GDestroyNotify free_fn;
};

static void free_snapshot(HistoryStack *stack, gpointer snap) {
    if (snap && stack->free_fn) stack->free_fn(snap);
}

static void clear_array(HistoryStack *stack, gpointer *arr, int *count) {
    for (int i = 0; i < *count; i++) {
        free_snapshot(stack, arr[i]);
        arr[i] = NULL;
    }
    *count = 0;
}

/* Кладёт снимок наверх; если места нет — выкидывает самый старый */
static void push_bounded(HistoryStack *stack, gpointer *arr, int *count, gpointer snap) {
    if (*count == HISTORY_MAX_STEPS) {
        free_snapshot(stack, arr[0]);
        for (int i = 1; i < HISTORY_MAX_STEPS; i++) {
            arr[i - 1] = arr[i];
        }
        (*count)--;
    }
    arr[(*count)++] = snap;
}

HistoryStack *history_new(GDestroyNotify free_fn) {
    HistoryStack *stack = g_new0(HistoryStack, 1);
    stack->free_fn = free_fn;
    return stack;
}

void history_free(HistoryStack *stack) {
    if (!stack) return;
    history_clear(stack);
    g_free(stack);
}

void history_clear(HistoryStack *stack) {
    if (!stack) return;
    clear_array(stack, stack->undo, &stack->undo_count);
    clear_array(stack, stack->redo, &stack->redo_count);
}

void history_push(HistoryStack *stack, gpointer snapshot) {
    if (!stack || !snapshot) return;
    clear_array(stack, stack->redo, &stack->redo_count);
    push_bounded(stack, stack->undo, &stack->undo_count, snapshot);
}

gpointer history_undo(HistoryStack *stack, gpointer current) {
    if (!stack || stack->undo_count == 0) {
        if (stack) free_snapshot(stack, current);
        return NULL;
    }
    gpointer prev = stack->undo[--stack->undo_count];
    stack->undo[stack->undo_count] = NULL;
    if (current) push_bounded(stack, stack->redo, &stack->redo_count, current);
    return prev;
}

gpointer history_redo(HistoryStack *stack, gpointer current) {
    if (!stack || stack->redo_count == 0) {
        if (stack) free_snapshot(stack, current);
        return NULL;
    }
    gpointer next = stack->redo[--stack->redo_count];
    stack->redo[stack->redo_count] = NULL;
    if (current) push_bounded(stack, stack->undo, &stack->undo_count, current);
    return next;
}

bool history_can_undo(const HistoryStack *stack) {
    return stack && stack->undo_count > 0;
}

bool history_can_redo(const HistoryStack *stack) {
    return stack && stack->redo_count > 0;
}

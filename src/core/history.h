#ifndef TINYPIX_HISTORY_H
#define TINYPIX_HISTORY_H

#include <glib.h>
#include <stdbool.h>

#define HISTORY_MAX_STEPS 10

/* Стек Undo/Redo из непрозрачных снимков состояния.
 * Что лежит в снимке, решает вызывающий код; стек только хранит и освобождает их. */
typedef struct HistoryStack HistoryStack;

HistoryStack *history_new(GDestroyNotify free_fn);
void          history_free(HistoryStack *stack);
void          history_clear(HistoryStack *stack);

/* Забирает владение snapshot и очищает Redo. При переполнении выкидывает самый старый шаг. */
void          history_push(HistoryStack *stack, gpointer snapshot);

/* Забирает владение current (текущее состояние уходит в противоположный стек)
 * и возвращает снимок, которым теперь владеет вызывающий. NULL — шагать некуда. */
gpointer      history_undo(HistoryStack *stack, gpointer current);
gpointer      history_redo(HistoryStack *stack, gpointer current);

bool          history_can_undo(const HistoryStack *stack);
bool          history_can_redo(const HistoryStack *stack);

#endif /* TINYPIX_HISTORY_H */

#ifndef STUDENT_H
#define STUDENT_H

#include "common.h"

void student_menu(AppState *state);

int student_find_index_by_id(const AppState *state, const char *id);
const Student *student_find_by_id(const AppState *state, const char *id);

int student_add(AppState *state, const Student *student);
void student_view_all(const AppState *state);
void student_search(const AppState *state);
void student_edit(AppState *state);
void student_delete(AppState *state);
void student_sort_menu(AppState *state);

#endif /* STUDENT_H */

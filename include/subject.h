#ifndef SUBJECT_H
#define SUBJECT_H

#include "common.h"

void subject_menu(AppState *state);

int subject_find_index_by_code(const AppState *state, const char *code);
const Subject *subject_find_by_code(const AppState *state, const char *code);

int enrollment_exists(const AppState *state, const char *student_id, const char *subject_code);
int enrollment_add(AppState *state, const char *student_id, const char *subject_code);
int enrollment_remove(AppState *state, const char *student_id, const char *subject_code);

void subject_add_interactive(AppState *state);
void subject_view_all(const AppState *state);
void subject_view_details(const AppState *state);
void subject_assign_menu(AppState *state);
void subject_edit(AppState *state);
void subject_delete(AppState *state);

#endif /* SUBJECT_H */

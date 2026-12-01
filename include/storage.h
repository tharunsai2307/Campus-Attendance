#ifndef STORAGE_H
#define STORAGE_H

#include "common.h"

void app_state_init(AppState *state);
void app_state_free(AppState *state);

int storage_load_all(AppState *state);
int storage_save_students(const AppState *state);
int storage_save_subjects(const AppState *state);
int storage_save_enrollments(const AppState *state);
int storage_save_attendance(const AppState *state);
int storage_save_settings(const AppState *state);
int storage_save_users(const AppState *state);
int storage_save_od_requests(const AppState *state);
int storage_save_all(const AppState *state);

int storage_create_backup(const AppState *state);
int storage_restore_backup(AppState *state);

#endif /* STORAGE_H */

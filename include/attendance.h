#ifndef ATTENDANCE_H
#define ATTENDANCE_H

#include "common.h"

void attendance_menu(AppState *state);

const char *attendance_status_label(AttendanceStatus status);
int attendance_find_duplicate(const AppState *state, const char *student_id,
                              const char *subject_code, const char *date, int session_no);
int attendance_find_index_by_id(const AppState *state, int record_id);
int attendance_add_record(AppState *state, const char *student_id,
                          const char *subject_code, const char *date,
                          int session_no, AttendanceStatus status);

void attendance_mark_session(AppState *state);
void attendance_mark_single(AppState *state);
void attendance_view_student(const AppState *state);
void attendance_view_subject(const AppState *state);
void attendance_edit_record(AppState *state);
void attendance_delete_record(AppState *state);

#endif /* ATTENDANCE_H */

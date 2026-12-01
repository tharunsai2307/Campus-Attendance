#include "attendance.h"
#include "student.h"
#include "subject.h"
#include "storage.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *attendance_status_label(AttendanceStatus status) {
    switch (status) {
        case ATT_PRESENT: return "Present";
        case ATT_ABSENT:  return "Absent";
        case ATT_ON_DUTY: return "On-Duty";
        default:          return "Unknown";
    }
}

int attendance_find_duplicate(const AppState *state, const char *student_id,
                              const char *subject_code, const char *date, int session_no) {
    for (size_t i = 0; i < state->attendance_count; ++i) {
        const AttendanceRecord *r = &state->attendance[i];
        if (str_casecmp_local(r->student_id, student_id) == 0 &&
            str_casecmp_local(r->subject_code, subject_code) == 0 &&
            strcmp(r->date, date) == 0 &&
            r->session_no == session_no) {
            return (int)i;
        }
    }
    return -1;
}

int attendance_find_index_by_id(const AppState *state, int record_id) {
    for (size_t i = 0; i < state->attendance_count; ++i) {
        if (state->attendance[i].id == record_id) return (int)i;
    }
    return -1;
}

int attendance_add_record(AppState *state, const char *student_id,
                          const char *subject_code, const char *date,
                          int session_no, AttendanceStatus status) {
    if (!student_find_by_id(state, student_id)) return -1;
    if (!subject_find_by_code(state, subject_code)) return -1;
    if (!enrollment_exists(state, student_id, subject_code)) return -2;
    if (!is_valid_date(date)) return -3;
    if (attendance_find_duplicate(state, student_id, subject_code, date, session_no) >= 0) {
        return 0; /* Duplicate */
    }

    if (state->attendance_count == state->attendance_cap) {
        size_t new_cap = state->attendance_cap == 0 ? 128 : state->attendance_cap * 2;
        AttendanceRecord *resized = realloc(state->attendance, new_cap * sizeof(AttendanceRecord));
        if (!resized) return -4;
        state->attendance = resized;
        state->attendance_cap = new_cap;
    }

    AttendanceRecord *r = &state->attendance[state->attendance_count++];
    memset(r, 0, sizeof(*r));
    r->id = state->next_attendance_id++;
    snprintf(r->student_id, sizeof(r->student_id), "%s", student_id);
    snprintf(r->subject_code, sizeof(r->subject_code), "%s", subject_code);
    snprintf(r->date, sizeof(r->date), "%s", date);
    r->session_no = session_no;
    r->status = status;
    return 1;
}

static int read_status_input(AttendanceStatus *out) {
    char buf[16];
    while (1) {
        printf("Status [P=Present, A=Absent, O=On-Duty]: ");
        if (!read_line(buf, sizeof(buf))) return 0;
        if (str_casecmp_local(buf, "P") == 0 || str_casecmp_local(buf, "PRESENT") == 0) {
            *out = ATT_PRESENT;
            return 1;
        }
        if (str_casecmp_local(buf, "A") == 0 || str_casecmp_local(buf, "ABSENT") == 0) {
            *out = ATT_ABSENT;
            return 1;
        }
        if (str_casecmp_local(buf, "O") == 0 || str_casecmp_local(buf, "OD") == 0 ||
            str_casecmp_local(buf, "ON-DUTY") == 0) {
            *out = ATT_ON_DUTY;
            return 1;
        }
        ui_print_error("Invalid status. Enter P, A, or O.");
    }
}

void attendance_mark_session(AppState *state) {
    ui_print_header("Mark Session Attendance (Class-Wide)");
    if (state->subject_count == 0) {
        ui_print_info("No subjects available.");
        return;
    }

    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) return;
    str_to_upper(code);
    const Subject *sub = subject_find_by_code(state, code);
    if (!sub) {
        ui_print_error("Subject not found.");
        return;
    }

    char date[MAX_DATE_LEN];
    if (!read_date_input("Session Date", date, sizeof(date), 1)) return;

    int session_no = 1;
    if (!read_int_range("Session Number (1-10): ", 1, 10, &session_no)) return;

    int enrolled_found = 0;
    int marked = 0, skipped_dup = 0;

    printf("\nMarking %s (%s) | Date: %s | Session: %d\n", sub->code, sub->name, date, session_no);
    ui_print_divider('-', 65);

    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].subject_code, sub->code) != 0) continue;
        const Student *st = student_find_by_id(state, state->enrollments[i].student_id);
        if (!st) continue;
        enrolled_found++;

        if (attendance_find_duplicate(state, st->id, sub->code, date, session_no) >= 0) {
            printf("  %-10s %-22s -> Already marked for this session (skipped)\n",
                   st->id, st->name);
            skipped_dup++;
            continue;
        }

        printf("  %-10s %-22s | ", st->id, st->name);
        AttendanceStatus status = ATT_PRESENT;
        if (!read_status_input(&status)) return;

        if (attendance_add_record(state, st->id, sub->code, date, session_no, status) == 1) {
            marked++;
        }
    }

    if (enrolled_found == 0) {
        ui_print_warning("No students are enrolled in this subject.");
        return;
    }

    if (storage_save_attendance(state)) {
        char msg[128];
        snprintf(msg, sizeof(msg), "Session saved: %d recorded, %d duplicate(s) skipped.",
                 marked, skipped_dup);
        ui_print_success(msg);
    } else {
        ui_print_error("Failed to save attendance data.");
    }
}

void attendance_mark_single(AppState *state) {
    ui_print_header("Mark Individual Student Attendance");
    char sid[MAX_ID_LEN];
    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Student ID: ", sid, sizeof(sid))) return;
    str_to_upper(sid);
    if (!student_find_by_id(state, sid)) {
        ui_print_error("Student not found.");
        return;
    }

    if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) return;
    str_to_upper(code);
    if (!subject_find_by_code(state, code)) {
        ui_print_error("Subject not found.");
        return;
    }

    if (!enrollment_exists(state, sid, code)) {
        ui_print_error("Student is not enrolled in this subject. Assign the subject first.");
        return;
    }

    char date[MAX_DATE_LEN];
    if (!read_date_input("Date", date, sizeof(date), 1)) return;

    int session_no = 1;
    if (!read_int_range("Session Number (1-10): ", 1, 10, &session_no)) return;

    AttendanceStatus status = ATT_PRESENT;
    if (!read_status_input(&status)) return;

    int res = attendance_add_record(state, sid, code, date, session_no, status);
    if (res == 1) {
        if (storage_save_attendance(state)) {
            ui_print_success("Attendance recorded and saved.");
        } else {
            ui_print_error("Recorded in memory, but failed to save to disk.");
        }
    } else if (res == 0) {
        ui_print_error("Duplicate entry: attendance already exists for this student, subject, date, and session.");
    } else {
        ui_print_error("Failed to add attendance record.");
    }
}

void attendance_view_student(const AppState *state) {
    ui_print_header("Student Attendance History");
    char sid[MAX_ID_LEN];
    if (!read_nonempty_string("Enter Student ID: ", sid, sizeof(sid))) return;
    str_to_upper(sid);

    const Student *st = student_find_by_id(state, sid);
    if (!st) {
        ui_print_error("Student not found.");
        return;
    }

    char filter_code[MAX_SUBJ_CODE_LEN];
    if (!read_optional_string("Filter by Subject Code (or press Enter for all): ",
                              filter_code, sizeof(filter_code))) return;
    str_to_upper(filter_code);

    printf("\nAttendance History for %s (%s)\n", st->name, st->id);
    printf("%-6s %-10s %-12s %-8s %-10s\n", "RecID", "Subject", "Date", "Session", "Status");
    ui_print_divider('-', 52);

    size_t count = 0;
    for (size_t i = 0; i < state->attendance_count; ++i) {
        const AttendanceRecord *r = &state->attendance[i];
        if (str_casecmp_local(r->student_id, st->id) != 0) continue;
        if (filter_code[0] != '\0' && str_casecmp_local(r->subject_code, filter_code) != 0) continue;

        printf("%-6d %-10s %-12s %-8d %-10s\n",
               r->id, r->subject_code, r->date, r->session_no, attendance_status_label(r->status));
        count++;
    }
    if (count == 0) {
        ui_print_info("No attendance records found.");
    } else {
        printf("\nTotal Records: %zu\n", count);
    }
}

void attendance_view_subject(const AppState *state) {
    ui_print_header("Subject Attendance Records");
    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) return;
    str_to_upper(code);

    const Subject *sub = subject_find_by_code(state, code);
    if (!sub) {
        ui_print_error("Subject not found.");
        return;
    }

    char filter_date[MAX_DATE_LEN];
    if (!read_optional_string("Filter by Date YYYY-MM-DD (or press Enter for all): ",
                              filter_date, sizeof(filter_date))) return;
    if (filter_date[0] != '\0' && !is_valid_date(filter_date)) {
        ui_print_error("Invalid date format.");
        return;
    }

    printf("\nAttendance Records for %s - %s\n", sub->code, sub->name);
    printf("%-6s %-10s %-22s %-12s %-8s %-10s\n",
           "RecID", "StudentID", "Name", "Date", "Session", "Status");
    ui_print_divider('-', 74);

    size_t count = 0;
    for (size_t i = 0; i < state->attendance_count; ++i) {
        const AttendanceRecord *r = &state->attendance[i];
        if (str_casecmp_local(r->subject_code, sub->code) != 0) continue;
        if (filter_date[0] != '\0' && strcmp(r->date, filter_date) != 0) continue;
        const Student *st = student_find_by_id(state, r->student_id);
        printf("%-6d %-10s %-22.22s %-12s %-8d %-10s\n",
               r->id, r->student_id, st ? st->name : "Unknown",
               r->date, r->session_no, attendance_status_label(r->status));
        count++;
    }
    if (count == 0) {
        ui_print_info("No attendance records found.");
    } else {
        printf("\nTotal Records: %zu\n", count);
    }
}

void attendance_edit_record(AppState *state) {
    ui_print_header("Modify Attendance Record");
    if (state->attendance_count == 0) {
        ui_print_info("No attendance records exist.");
        return;
    }

    int rec_id = 0;
    if (!read_int_range("Enter Attendance Record ID (RecID): ", 1, 10000000, &rec_id)) return;

    int idx = attendance_find_index_by_id(state, rec_id);
    if (idx < 0) {
        ui_print_error("Attendance Record ID not found.");
        return;
    }

    AttendanceRecord *r = &state->attendance[idx];
    printf("Record #%d: Student %s | Subject %s | Date %s | Session %d | Current Status: %s\n",
           r->id, r->student_id, r->subject_code, r->date, r->session_no,
           attendance_status_label(r->status));

    AttendanceStatus new_status = r->status;
    if (!read_status_input(&new_status)) return;
    r->status = new_status;

    if (storage_save_attendance(state)) {
        ui_print_success("Attendance record updated.");
    } else {
        ui_print_error("Failed to save updated record.");
    }
}

void attendance_delete_record(AppState *state) {
    ui_print_header("Delete Attendance Record");
    if (state->attendance_count == 0) {
        ui_print_info("No attendance records exist.");
        return;
    }

    int rec_id = 0;
    if (!read_int_range("Enter Attendance Record ID (RecID) to delete: ", 1, 10000000, &rec_id)) return;

    int idx = attendance_find_index_by_id(state, rec_id);
    if (idx < 0) {
        ui_print_error("Attendance Record ID not found.");
        return;
    }

    const AttendanceRecord *r = &state->attendance[idx];
    printf("Record #%d: %s | %s | %s (Session %d) -> %s\n",
           r->id, r->student_id, r->subject_code, r->date, r->session_no,
           attendance_status_label(r->status));
    if (!read_confirm("Delete this attendance record?")) {
        ui_print_info("Cancelled.");
        return;
    }

    for (size_t i = (size_t)idx; i + 1 < state->attendance_count; ++i) {
        state->attendance[i] = state->attendance[i + 1];
    }
    state->attendance_count--;

    if (storage_save_attendance(state)) {
        ui_print_success("Attendance record deleted.");
    } else {
        ui_print_error("Failed to save changes.");
    }
}

void attendance_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("Module 3: Attendance Management");
        printf("1. Mark Session Attendance (Entire Subject)\n");
        printf("2. Mark Individual Student Attendance\n");
        printf("3. View Attendance History (Individual Student)\n");
        printf("4. View Subject Attendance Records\n");
        printf("5. Modify Attendance Record\n");
        printf("6. Delete Attendance Record\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Enter choice: ", 0, 6, &choice)) return;

        switch (choice) {
            case 1: attendance_mark_session(state); pause_screen(); break;
            case 2: attendance_mark_single(state); pause_screen(); break;
            case 3: attendance_view_student(state); pause_screen(); break;
            case 4: attendance_view_subject(state); pause_screen(); break;
            case 5: attendance_edit_record(state); pause_screen(); break;
            case 6: attendance_delete_record(state); pause_screen(); break;
            case 0: break;
        }
    }
}

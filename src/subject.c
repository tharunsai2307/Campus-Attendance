#include "subject.h"
#include "student.h"
#include "storage.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int subject_find_index_by_code(const AppState *state, const char *code) {
    if (!state || !code) return -1;
    for (size_t i = 0; i < state->subject_count; ++i) {
        if (str_casecmp_local(state->subjects[i].code, code) == 0) {
            return (int)i;
        }
    }
    return -1;
}

const Subject *subject_find_by_code(const AppState *state, const char *code) {
    int idx = subject_find_index_by_code(state, code);
    return (idx >= 0) ? &state->subjects[idx] : NULL;
}

int enrollment_exists(const AppState *state, const char *student_id, const char *subject_code) {
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].student_id, student_id) == 0 &&
            str_casecmp_local(state->enrollments[i].subject_code, subject_code) == 0) {
            return 1;
        }
    }
    return 0;
}

int enrollment_add(AppState *state, const char *student_id, const char *subject_code) {
    const Student *st = student_find_by_id(state, student_id);
    const Subject *sub = subject_find_by_code(state, subject_code);
    if (!st || !sub) return -1;
    if (st->semester != sub->semester) return -2; /* Semester mismatch */
    if (enrollment_exists(state, st->id, sub->code)) return 0;

    if (state->enrollment_count == state->enrollment_cap) {
        size_t new_cap = state->enrollment_cap == 0 ? 32 : state->enrollment_cap * 2;
        Enrollment *resized = realloc(state->enrollments, new_cap * sizeof(Enrollment));
        if (!resized) return -3;
        state->enrollments = resized;
        state->enrollment_cap = new_cap;
    }

    Enrollment *e = &state->enrollments[state->enrollment_count++];
    snprintf(e->student_id, sizeof(e->student_id), "%s", st->id);
    snprintf(e->subject_code, sizeof(e->subject_code), "%s", sub->code);
    return storage_save_enrollments(state) ? 1 : -3;
}

int enrollment_remove(AppState *state, const char *student_id, const char *subject_code) {
    int removed = 0;
    size_t write_e = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].student_id, student_id) == 0 &&
            str_casecmp_local(state->enrollments[i].subject_code, subject_code) == 0) {
            removed = 1;
        } else {
            state->enrollments[write_e++] = state->enrollments[i];
        }
    }
    state->enrollment_count = write_e;
    if (!removed) return 0;

    /* Remove associated attendance records to maintain consistency */
    size_t write_a = 0;
    for (size_t i = 0; i < state->attendance_count; ++i) {
        if (str_casecmp_local(state->attendance[i].student_id, student_id) == 0 &&
            str_casecmp_local(state->attendance[i].subject_code, subject_code) == 0) {
            continue;
        }
        state->attendance[write_a++] = state->attendance[i];
    }
    state->attendance_count = write_a;

    storage_save_enrollments(state);
    storage_save_attendance(state);
    return 1;
}

void subject_add_interactive(AppState *state) {
    ui_print_header("Add New Subject");
    Subject sub;
    memset(&sub, 0, sizeof(sub));

    while (1) {
        if (!read_nonempty_string("Subject Code (e.g., CS401): ", sub.code, sizeof(sub.code))) return;
        str_to_upper(sub.code);
        if (subject_find_index_by_code(state, sub.code) >= 0) {
            ui_print_error("Subject code already exists. Enter a unique code.");
            continue;
        }
        break;
    }

    if (!read_nonempty_string("Subject Name: ", sub.name, sizeof(sub.name))) return;
    if (!read_nonempty_string("Faculty Name: ", sub.faculty, sizeof(sub.faculty))) return;
    if (!read_int_range("Semester (1-12): ", 1, 12, &sub.semester)) return;

    char prompt[128];
    snprintf(prompt, sizeof(prompt), "Total Planned Classes for Semester (1-300, e.g., %d): ",
             state->settings.default_planned_classes);
    if (!read_int_range(prompt, 1, 300, &sub.total_planned_classes)) return;

    if (state->subject_count == state->subject_cap) {
        size_t new_cap = state->subject_cap == 0 ? 8 : state->subject_cap * 2;
        Subject *resized = realloc(state->subjects, new_cap * sizeof(Subject));
        if (!resized) {
            ui_print_error("Memory allocation failed.");
            return;
        }
        state->subjects = resized;
        state->subject_cap = new_cap;
    }

    state->subjects[state->subject_count++] = sub;
    if (storage_save_subjects(state)) {
        ui_print_success("Subject added successfully.");
    } else {
        ui_print_error("Failed to save subject.");
    }
}

static size_t count_enrolled_in_subject(const AppState *state, const char *code) {
    size_t c = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].subject_code, code) == 0) c++;
    }
    return c;
}

void subject_view_all(const AppState *state) {
    ui_print_header("All Subjects");
    if (state->subject_count == 0) {
        ui_print_info("No subjects available.");
        return;
    }

    printf("\n%-10s %-28s %-20s %-4s %-8s %-9s\n",
           "Code", "Subject Name", "Faculty", "Sem", "Planned", "Enrolled");
    ui_print_divider('-', 84);

    for (size_t i = 0; i < state->subject_count; ++i) {
        const Subject *s = &state->subjects[i];
        size_t enrolled = count_enrolled_in_subject(state, s->code);
        printf("%-10.10s %-28.28s %-20.20s %-4d %-8d %-9zu\n",
               s->code, s->name, s->faculty, s->semester, s->total_planned_classes, enrolled);
    }
    printf("\nTotal Subjects: %zu\n", state->subject_count);
}

void subject_view_details(const AppState *state) {
    ui_print_header("Subject Details & Enrolled Students");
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

    printf("\nCode:            %s\n", sub->code);
    printf("Name:            %s\n", sub->name);
    printf("Faculty:         %s\n", sub->faculty);
    printf("Semester:        %d\n", sub->semester);
    printf("Planned Classes: %d\n", sub->total_planned_classes);

    printf("\nEnrolled Students:\n");
    ui_print_divider('-', 58);
    size_t count = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].subject_code, sub->code) == 0) {
            const Student *st = student_find_by_id(state, state->enrollments[i].student_id);
            if (st) {
                printf("  %-10s %-24s %-6s Sem %d Sec %s\n",
                       st->id, st->name, st->department, st->semester, st->section);
                count++;
            }
        }
    }
    if (count == 0) {
        ui_print_info("No students enrolled in this subject yet.");
    } else {
        printf("\nTotal Enrolled: %zu\n", count);
    }
}

void subject_assign_menu(AppState *state) {
    ui_print_header("Assign Subject to Students");
    if (state->subject_count == 0 || state->student_count == 0) {
        ui_print_warning("Ensure at least one subject and one student exist first.");
        return;
    }

    printf("1. Assign Subject to an Individual Student\n");
    printf("2. Assign Subject to a Student Group (Department + Semester [+ Section])\n");
    printf("3. Unassign Student from a Subject\n");
    printf("0. Back\n");

    int choice = 0;
    if (!read_int_range("Select option: ", 0, 3, &choice) || choice == 0) return;

    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) return;
    str_to_upper(code);
    const Subject *sub = subject_find_by_code(state, code);
    if (!sub) {
        ui_print_error("Subject code not found.");
        return;
    }

    if (choice == 1) {
        char sid[MAX_ID_LEN];
        if (!read_nonempty_string("Enter Student ID: ", sid, sizeof(sid))) return;
        str_to_upper(sid);
        const Student *st = student_find_by_id(state, sid);
        if (!st) {
            ui_print_error("Student ID not found.");
            return;
        }
        int res = enrollment_add(state, st->id, sub->code);
        if (res == 1) ui_print_success("Student assigned to subject.");
        else if (res == 0) ui_print_warning("Student is already assigned to this subject.");
        else if (res == -2) {
            char msg[128];
            snprintf(msg, sizeof(msg),
                     "Semester mismatch: Student %s is in Sem %d, but %s is a Sem %d subject.",
                     st->id, st->semester, sub->code, sub->semester);
            ui_print_error(msg);
        } else {
            ui_print_error("Failed to assign subject.");
        }
    } else if (choice == 2) {
        char dept[MAX_DEPT_LEN];
        char sec[MAX_SECTION_LEN];
        if (!read_nonempty_string("Enter Department (or ALL): ", dept, sizeof(dept))) return;
        str_to_upper(dept);
        if (!read_optional_string("Enter Section (or press Enter for all sections): ", sec, sizeof(sec))) return;
        str_to_upper(sec);

        int added = 0, skipped = 0;
        for (size_t i = 0; i < state->student_count; ++i) {
            const Student *st = &state->students[i];
            if (st->semester != sub->semester) continue;
            if (str_casecmp_local(dept, "ALL") != 0 &&
                str_casecmp_local(st->department, dept) != 0) continue;
            if (sec[0] != '\0' && str_casecmp_local(st->section, sec) != 0) continue;

            int res = enrollment_add(state, st->id, sub->code);
            if (res == 1) added++;
            else if (res == 0) skipped++;
        }
        char msg[128];
        snprintf(msg, sizeof(msg), "Group assignment complete: %d added, %d already enrolled.",
                 added, skipped);
        ui_print_success(msg);
    } else if (choice == 3) {
        char sid[MAX_ID_LEN];
        if (!read_nonempty_string("Enter Student ID to unassign: ", sid, sizeof(sid))) return;
        str_to_upper(sid);
        if (!enrollment_exists(state, sid, sub->code)) {
            ui_print_warning("This student is not enrolled in the specified subject.");
            return;
        }
        ui_print_warning("Unassigning will also remove any attendance records for this student in this subject.");
        if (!read_confirm("Proceed with unassignment?")) {
            ui_print_info("Cancelled.");
            return;
        }
        if (enrollment_remove(state, sid, sub->code)) {
            ui_print_success("Student unassigned and related attendance cleaned up.");
        } else {
            ui_print_error("Failed to unassign student.");
        }
    }
}

void subject_edit(AppState *state) {
    ui_print_header("Modify Subject");
    if (state->subject_count == 0) {
        ui_print_info("No subjects available.");
        return;
    }
    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Subject Code to edit: ", code, sizeof(code))) return;
    str_to_upper(code);

    int idx = subject_find_index_by_code(state, code);
    if (idx < 0) {
        ui_print_error("Subject not found.");
        return;
    }

    Subject *sub = &state->subjects[idx];
    printf("Editing Subject: %s (%s)\n", sub->name, sub->code);
    ui_print_info("Press Enter to keep current values.");

    char buf[MAX_SUBJ_NAME_LEN];
    printf("Current Name [%s]: ", sub->name);
    if (read_line(buf, sizeof(buf)) && buf[0] != '\0') {
        snprintf(sub->name, sizeof(sub->name), "%s", buf);
    }

    printf("Current Faculty [%s]: ", sub->faculty);
    if (read_line(buf, sizeof(buf)) && buf[0] != '\0') {
        snprintf(sub->faculty, sizeof(sub->faculty), "%s", buf);
    }

    printf("Current Semester [%d] (1-12, or 0 to keep): ", sub->semester);
    int sem = 0;
    if (read_int_range("", 0, 12, &sem) && sem >= 1) {
        sub->semester = sem;
    }

    printf("Current Planned Classes [%d] (1-300, or 0 to keep): ", sub->total_planned_classes);
    int planned = 0;
    if (read_int_range("", 0, 300, &planned) && planned >= 1) {
        sub->total_planned_classes = planned;
    }

    if (storage_save_subjects(state)) {
        ui_print_success("Subject updated successfully.");
    } else {
        ui_print_error("Failed to save subject changes.");
    }
}

void subject_delete(AppState *state) {
    ui_print_header("Remove Subject");
    if (state->subject_count == 0) {
        ui_print_info("No subjects available.");
        return;
    }
    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Subject Code to remove: ", code, sizeof(code))) return;
    str_to_upper(code);

    int idx = subject_find_index_by_code(state, code);
    if (idx < 0) {
        ui_print_error("Subject not found.");
        return;
    }

    printf("Subject to remove: %s - %s (Sem %d)\n",
           state->subjects[idx].code, state->subjects[idx].name, state->subjects[idx].semester);
    ui_print_warning("This will also delete all enrollments and attendance records for this subject.");
    if (!read_confirm("Are you sure you want to remove this subject?")) {
        ui_print_info("Cancelled.");
        return;
    }

    storage_create_backup(state);

    for (size_t i = (size_t)idx; i + 1 < state->subject_count; ++i) {
        state->subjects[i] = state->subjects[i + 1];
    }
    state->subject_count--;

    size_t write_e = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].subject_code, code) != 0) {
            state->enrollments[write_e++] = state->enrollments[i];
        }
    }
    state->enrollment_count = write_e;

    size_t write_a = 0;
    for (size_t i = 0; i < state->attendance_count; ++i) {
        if (str_casecmp_local(state->attendance[i].subject_code, code) != 0) {
            state->attendance[write_a++] = state->attendance[i];
        }
    }
    state->attendance_count = write_a;

    if (storage_save_subjects(state) &&
        storage_save_enrollments(state) &&
        storage_save_attendance(state)) {
        ui_print_success("Subject and associated records removed.");
    } else {
        ui_print_error("Error saving changes.");
    }
}

void subject_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("Module 2: Subject Management");
        printf("1. Add New Subject\n");
        printf("2. View All Subjects\n");
        printf("3. View Subject Details & Enrolled Students\n");
        printf("4. Assign / Unassign Subject to Students or Groups\n");
        printf("5. Modify Subject\n");
        printf("6. Remove Subject\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Enter choice: ", 0, 6, &choice)) return;

        switch (choice) {
            case 1: subject_add_interactive(state); pause_screen(); break;
            case 2: subject_view_all(state); pause_screen(); break;
            case 3: subject_view_details(state); pause_screen(); break;
            case 4: subject_assign_menu(state); pause_screen(); break;
            case 5: subject_edit(state); pause_screen(); break;
            case 6: subject_delete(state); pause_screen(); break;
            case 0: break;
        }
    }
}

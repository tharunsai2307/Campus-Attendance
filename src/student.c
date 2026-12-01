#include "student.h"
#include "eligibility.h"
#include "storage.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int student_find_index_by_id(const AppState *state, const char *id) {
    if (!state || !id) return -1;
    for (size_t i = 0; i < state->student_count; ++i) {
        if (str_casecmp_local(state->students[i].id, id) == 0) {
            return (int)i;
        }
    }
    return -1;
}

const Student *student_find_by_id(const AppState *state, const char *id) {
    int idx = student_find_index_by_id(state, id);
    return (idx >= 0) ? &state->students[idx] : NULL;
}

int student_add(AppState *state, const Student *student) {
    if (student_find_index_by_id(state, student->id) >= 0) {
        return 0; /* Duplicate ID */
    }
    if (state->student_count == state->student_cap) {
        size_t new_cap = state->student_cap == 0 ? 16 : state->student_cap * 2;
        Student *resized = realloc(state->students, new_cap * sizeof(Student));
        if (!resized) return -1;
        state->students = resized;
        state->student_cap = new_cap;
    }
    state->students[state->student_count++] = *student;
    return storage_save_students(state) ? 1 : -1;
}

static void student_add_interactive(AppState *state) {
    ui_print_header("Register New Student");
    Student s;
    memset(&s, 0, sizeof(s));

    while (1) {
        if (!read_nonempty_string("Student ID (e.g., CS2405): ", s.id, sizeof(s.id))) return;
        str_to_upper(s.id);
        if (student_find_index_by_id(state, s.id) >= 0) {
            ui_print_error("A student with this ID already exists. Enter a unique ID.");
            continue;
        }
        break;
    }

    if (!read_nonempty_string("Full Name: ", s.name, sizeof(s.name))) return;
    if (!read_nonempty_string("Department (e.g., CSE, ECE): ", s.department, sizeof(s.department))) return;
    str_to_upper(s.department);
    if (!read_int_range("Year (1-6): ", 1, 6, &s.year)) return;
    if (!read_int_range("Semester (1-12): ", 1, 12, &s.semester)) return;
    if (!read_nonempty_string("Section (e.g., A): ", s.section, sizeof(s.section))) return;
    str_to_upper(s.section);

    while (1) {
        if (!read_nonempty_string("Email: ", s.email, sizeof(s.email))) return;
        if (is_valid_email_basic(s.email)) break;
        ui_print_error("Invalid email format. Example: name@campus.edu");
    }

    int res = student_add(state, &s);
    if (res == 1) {
        ui_print_success("Student registered and saved successfully.");
    } else if (res == 0) {
        ui_print_error("Duplicate Student ID.");
    } else {
        ui_print_error("Failed to save student record.");
    }
}

static void print_student_table_header(void) {
    printf("\n%-10s %-22s %-6s %-4s %-4s %-4s %-24s %9s\n",
           "ID", "Name", "Dept", "Yr", "Sem", "Sec", "Email", "Overall%");
    ui_print_divider('-', 90);
}

static void print_student_row(const AppState *state, const Student *s) {
    int att = 0, cond = 0, rem = 0;
    double pct = 0.0;
    RiskLevel risk = RISK_SAFE;
    int has_data = eligibility_calculate_student_overall(state, s->id, &att, &cond, &rem, &pct, &risk);

    char pct_buf[16];
    if (has_data && cond > 0) {
        snprintf(pct_buf, sizeof(pct_buf), "%.2f%%", pct);
    } else {
        snprintf(pct_buf, sizeof(pct_buf), "N/A");
    }

    printf("%-10.10s %-22.22s %-6.6s %-4d %-4d %-4.4s %-24.24s %9s\n",
           s->id, s->name, s->department, s->year, s->semester, s->section, s->email, pct_buf);
}

void student_view_all(const AppState *state) {
    ui_print_header("All Registered Students");
    if (state->student_count == 0) {
        ui_print_info("No students registered in the database.");
        return;
    }
    print_student_table_header();
    for (size_t i = 0; i < state->student_count; ++i) {
        print_student_row(state, &state->students[i]);
    }
    printf("\nTotal Students: %zu\n", state->student_count);
}

void student_search(const AppState *state) {
    ui_print_header("Search Students");
    if (state->student_count == 0) {
        ui_print_info("No students registered.");
        return;
    }
    char query[MAX_NAME_LEN];
    if (!read_nonempty_string("Enter Student ID or Name (partial match supported): ", query, sizeof(query))) {
        return;
    }

    size_t matches = 0;
    for (size_t i = 0; i < state->student_count; ++i) {
        const Student *s = &state->students[i];
        if (str_contains_ci(s->id, query) || str_contains_ci(s->name, query)) {
            if (matches == 0) print_student_table_header();
            print_student_row(state, s);
            matches++;
        }
    }
    if (matches == 0) {
        ui_print_warning("No matching students found.");
    } else {
        printf("\nFound %zu matching student(s).\n", matches);
    }
}

void student_edit(AppState *state) {
    ui_print_header("Edit Student Details");
    if (state->student_count == 0) {
        ui_print_info("No students registered.");
        return;
    }
    char id[MAX_ID_LEN];
    if (!read_nonempty_string("Enter Student ID to edit: ", id, sizeof(id))) return;
    str_to_upper(id);

    int idx = student_find_index_by_id(state, id);
    if (idx < 0) {
        ui_print_error("Student ID not found.");
        return;
    }

    Student *s = &state->students[idx];
    printf("Editing Student: %s (%s)\n", s->name, s->id);
    ui_print_info("Press Enter to keep the current value.");

    char buf[MAX_NAME_LEN];
    printf("Current Name [%s]: ", s->name);
    if (read_line(buf, sizeof(buf)) && buf[0] != '\0') {
        snprintf(s->name, sizeof(s->name), "%s", buf);
    }

    printf("Current Department [%s]: ", s->department);
    char dept_buf[MAX_DEPT_LEN];
    if (read_line(dept_buf, sizeof(dept_buf)) && dept_buf[0] != '\0') {
        str_to_upper(dept_buf);
        snprintf(s->department, sizeof(s->department), "%s", dept_buf);
    }

    printf("Current Year [%d] (enter new 1-6 or 0 to keep): ", s->year);
    int new_yr = 0;
    if (read_int_range("", 0, 6, &new_yr) && new_yr >= 1) {
        s->year = new_yr;
    }

    printf("Current Semester [%d] (enter new 1-12 or 0 to keep): ", s->semester);
    int new_sem = 0;
    if (read_int_range("", 0, 12, &new_sem) && new_sem >= 1) {
        s->semester = new_sem;
    }

    printf("Current Section [%s]: ", s->section);
    char sec_buf[MAX_SECTION_LEN];
    if (read_line(sec_buf, sizeof(sec_buf)) && sec_buf[0] != '\0') {
        str_to_upper(sec_buf);
        snprintf(s->section, sizeof(s->section), "%s", sec_buf);
    }

    while (1) {
        printf("Current Email [%s]: ", s->email);
        if (!read_line(buf, sizeof(buf)) || buf[0] == '\0') break;
        if (is_valid_email_basic(buf)) {
            snprintf(s->email, sizeof(s->email), "%s", buf);
            break;
        }
        ui_print_error("Invalid email format.");
    }

    if (storage_save_students(state)) {
        ui_print_success("Student details updated successfully.");
    } else {
        ui_print_error("Failed to persist student updates.");
    }
}

void student_delete(AppState *state) {
    ui_print_header("Delete Student Record");
    if (state->student_count == 0) {
        ui_print_info("No students registered.");
        return;
    }
    char id[MAX_ID_LEN];
    if (!read_nonempty_string("Enter Student ID to delete: ", id, sizeof(id))) return;
    str_to_upper(id);

    int idx = student_find_index_by_id(state, id);
    if (idx < 0) {
        ui_print_error("Student ID not found.");
        return;
    }

    printf("Student to delete: %s - %s (%s, Sem %d)\n",
           state->students[idx].id, state->students[idx].name,
           state->students[idx].department, state->students[idx].semester);
    ui_print_warning("This will also remove all enrollments and attendance records for this student.");
    if (!read_confirm("Are you sure you want to delete this student?")) {
        ui_print_info("Deletion cancelled.");
        return;
    }

    storage_create_backup(state);

    /* Remove student */
    for (size_t i = (size_t)idx; i + 1 < state->student_count; ++i) {
        state->students[i] = state->students[i + 1];
    }
    state->student_count--;

    /* Cascade delete enrollments */
    size_t write_e = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].student_id, id) != 0) {
            state->enrollments[write_e++] = state->enrollments[i];
        }
    }
    state->enrollment_count = write_e;

    /* Cascade delete attendance records */
    size_t write_a = 0;
    for (size_t i = 0; i < state->attendance_count; ++i) {
        if (str_casecmp_local(state->attendance[i].student_id, id) != 0) {
            state->attendance[write_a++] = state->attendance[i];
        }
    }
    state->attendance_count = write_a;

    if (storage_save_students(state) &&
        storage_save_enrollments(state) &&
        storage_save_attendance(state)) {
        ui_print_success("Student and related records deleted (backup saved in data/backups).");
    } else {
        ui_print_error("Error saving changes after deletion.");
    }
}

typedef struct {
    const Student *student;
    double attendance_pct;
    int has_data;
} StudentSortItem;

static int cmp_by_id(const void *a, const void *b) {
    const StudentSortItem *sa = (const StudentSortItem *)a;
    const StudentSortItem *sb = (const StudentSortItem *)b;
    return str_casecmp_local(sa->student->id, sb->student->id);
}

static int cmp_by_name(const void *a, const void *b) {
    const StudentSortItem *sa = (const StudentSortItem *)a;
    const StudentSortItem *sb = (const StudentSortItem *)b;
    int c = str_casecmp_local(sa->student->name, sb->student->name);
    return c != 0 ? c : str_casecmp_local(sa->student->id, sb->student->id);
}

static int cmp_by_att_desc(const void *a, const void *b) {
    const StudentSortItem *sa = (const StudentSortItem *)a;
    const StudentSortItem *sb = (const StudentSortItem *)b;
    if (sa->has_data != sb->has_data) return sb->has_data - sa->has_data;
    if (sb->attendance_pct > sa->attendance_pct) return 1;
    if (sb->attendance_pct < sa->attendance_pct) return -1;
    return str_casecmp_local(sa->student->id, sb->student->id);
}

void student_sort_menu(AppState *state) {
    ui_print_header("Sort & View Students");
    if (state->student_count == 0) {
        ui_print_info("No students registered.");
        return;
    }

    printf("1. Sort by Student ID (A-Z)\n");
    printf("2. Sort by Student Name (A-Z)\n");
    printf("3. Sort by Overall Attendance Percentage (High to Low)\n");
    printf("0. Back\n");

    int choice = 0;
    if (!read_int_range("Select option: ", 0, 3, &choice) || choice == 0) return;

    StudentSortItem *items = malloc(state->student_count * sizeof(StudentSortItem));
    if (!items) {
        ui_print_error("Memory allocation failed.");
        return;
    }

    for (size_t i = 0; i < state->student_count; ++i) {
        items[i].student = &state->students[i];
        int att = 0, cond = 0, rem = 0;
        double pct = 0.0;
        RiskLevel r = RISK_SAFE;
        items[i].has_data = eligibility_calculate_student_overall(
            state, state->students[i].id, &att, &cond, &rem, &pct, &r);
        items[i].attendance_pct = pct;
    }

    if (choice == 1) qsort(items, state->student_count, sizeof(StudentSortItem), cmp_by_id);
    else if (choice == 2) qsort(items, state->student_count, sizeof(StudentSortItem), cmp_by_name);
    else qsort(items, state->student_count, sizeof(StudentSortItem), cmp_by_att_desc);

    print_student_table_header();
    for (size_t i = 0; i < state->student_count; ++i) {
        print_student_row(state, items[i].student);
    }
    free(items);
}

void student_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("Module 1: Student Management");
        printf("1. Register New Student\n");
        printf("2. View All Students\n");
        printf("3. Search Students (by ID or Name)\n");
        printf("4. Edit Student Details\n");
        printf("5. Delete Student Record\n");
        printf("6. Sort & View Students (ID / Name / Attendance %%)\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Enter choice: ", 0, 6, &choice)) return;

        switch (choice) {
            case 1: student_add_interactive(state); pause_screen(); break;
            case 2: student_view_all(state); pause_screen(); break;
            case 3: student_search(state); pause_screen(); break;
            case 4: student_edit(state); pause_screen(); break;
            case 5: student_delete(state); pause_screen(); break;
            case 6: student_sort_menu(state); pause_screen(); break;
            case 0: break;
        }
    }
}

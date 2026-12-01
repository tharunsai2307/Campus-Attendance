#include "storage.h"
#include "utils.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAGIC_STUDENTS    0x43415354u /* CAST */
#define MAGIC_SUBJECTS    0x43415342u /* CASB */
#define MAGIC_ENROLLMENTS 0x4341454Eu /* CAEN */
#define MAGIC_ATTENDANCE  0x43414154u /* CAAT */
#define MAGIC_SETTINGS    0x43415345u /* CASE */
#define MAGIC_USERS       0x43415553u /* CAUS */
#define MAGIC_OD_REQUESTS 0x43414F44u /* CAOD */
#define STORAGE_VERSION   1u
#define MAX_REASONABLE_RECORDS 1000000u

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
} FileHeader;

static void init_default_settings(SystemSettings *s) {
    s->min_attendance_pct = 75.0;
    s->safe_margin_pct = 10.0;
    s->warning_below_margin_pct = 5.0;
    s->od_policy = OD_COUNT_AS_PRESENT;
    s->default_planned_classes = 40;
    s->use_colors = 1;
}

void app_state_init(AppState *state) {
    memset(state, 0, sizeof(*state));
    state->next_attendance_id = 1;
    state->next_od_request_id = 1;
    init_default_settings(&state->settings);
}

void app_state_free(AppState *state) {
    free(state->students);
    free(state->subjects);
    free(state->enrollments);
    free(state->attendance);
    free(state->users);
    free(state->od_requests);
    state->students = NULL;
    state->subjects = NULL;
    state->enrollments = NULL;
    state->attendance = NULL;
    state->users = NULL;
    state->od_requests = NULL;
    state->student_count = state->student_cap = 0;
    state->subject_count = state->subject_cap = 0;
    state->enrollment_count = state->enrollment_cap = 0;
    state->attendance_count = state->attendance_cap = 0;
    state->user_count = state->user_cap = 0;
    state->od_request_count = state->od_request_cap = 0;
}

static int ensure_storage_dirs(void) {
    int ok = 1;
    ok &= ensure_directory(DATA_DIR);
    ok &= ensure_directory(BACKUP_DIR);
    ok &= ensure_directory(REPORTS_DIR);
    return ok;
}

static int save_binary_array(const char *path, uint32_t magic, const void *data,
                             size_t elem_size, size_t count) {
    ensure_storage_dirs();
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return 0;
    }
    FileHeader hdr;
    hdr.magic = magic;
    hdr.version = STORAGE_VERSION;
    hdr.count = (uint32_t)count;

    if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1) {
        fclose(fp);
        return 0;
    }
    if (count > 0 && fwrite(data, elem_size, count, fp) != count) {
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return 1;
}

static int load_binary_array(const char *path, uint32_t expected_magic,
                             void **out_data, size_t *out_count, size_t *out_cap,
                             size_t elem_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        /* Missing file on first run is normal */
        return 1;
    }
    FileHeader hdr;
    if (fread(&hdr, sizeof(hdr), 1, fp) != 1) {
        fclose(fp);
        return 0;
    }
    if (hdr.magic != expected_magic || hdr.version != STORAGE_VERSION ||
        hdr.count > MAX_REASONABLE_RECORDS) {
        fclose(fp);
        return 0;
    }
    if (hdr.count == 0) {
        fclose(fp);
        *out_data = NULL;
        *out_count = 0;
        *out_cap = 0;
        return 1;
    }
    void *buf = malloc((size_t)hdr.count * elem_size);
    if (!buf) {
        fclose(fp);
        return 0;
    }
    if (fread(buf, elem_size, hdr.count, fp) != hdr.count) {
        free(buf);
        fclose(fp);
        return 0;
    }
    fclose(fp);
    *out_data = buf;
    *out_count = (size_t)hdr.count;
    *out_cap = (size_t)hdr.count;
    return 1;
}

int storage_save_students(const AppState *state) {
    return save_binary_array(FILE_STUDENTS, MAGIC_STUDENTS,
                             state->students, sizeof(Student), state->student_count);
}

int storage_save_subjects(const AppState *state) {
    return save_binary_array(FILE_SUBJECTS, MAGIC_SUBJECTS,
                             state->subjects, sizeof(Subject), state->subject_count);
}

int storage_save_enrollments(const AppState *state) {
    return save_binary_array(FILE_ENROLLMENTS, MAGIC_ENROLLMENTS,
                             state->enrollments, sizeof(Enrollment), state->enrollment_count);
}

int storage_save_attendance(const AppState *state) {
    return save_binary_array(FILE_ATTENDANCE, MAGIC_ATTENDANCE,
                             state->attendance, sizeof(AttendanceRecord), state->attendance_count);
}

int storage_save_settings(const AppState *state) {
    return save_binary_array(FILE_SETTINGS, MAGIC_SETTINGS,
                             &state->settings, sizeof(SystemSettings), 1);
}

int storage_save_users(const AppState *state) {
    return save_binary_array(FILE_USERS, MAGIC_USERS,
                             state->users, sizeof(UserAccount), state->user_count);
}

int storage_save_od_requests(const AppState *state) {
    return save_binary_array(FILE_OD_REQUESTS, MAGIC_OD_REQUESTS,
                             state->od_requests, sizeof(ODRequest), state->od_request_count);
}

int storage_save_all(const AppState *state) {
    int ok = 1;
    ok &= storage_save_students(state);
    ok &= storage_save_subjects(state);
    ok &= storage_save_enrollments(state);
    ok &= storage_save_attendance(state);
    ok &= storage_save_settings(state);
    ok &= storage_save_users(state);
    ok &= storage_save_od_requests(state);
    return ok;
}

int storage_load_all(AppState *state) {
    ensure_storage_dirs();
    int all_ok = 1;

    if (!load_binary_array(FILE_STUDENTS, MAGIC_STUDENTS,
                           (void **)&state->students, &state->student_count,
                           &state->student_cap, sizeof(Student))) {
        ui_print_warning("students.dat appears corrupted or unreadable. Starting with empty student list.");
        all_ok = 0;
    }
    if (!load_binary_array(FILE_SUBJECTS, MAGIC_SUBJECTS,
                           (void **)&state->subjects, &state->subject_count,
                           &state->subject_cap, sizeof(Subject))) {
        ui_print_warning("subjects.dat appears corrupted or unreadable. Starting with empty subject list.");
        all_ok = 0;
    }
    if (!load_binary_array(FILE_ENROLLMENTS, MAGIC_ENROLLMENTS,
                           (void **)&state->enrollments, &state->enrollment_count,
                           &state->enrollment_cap, sizeof(Enrollment))) {
        ui_print_warning("enrollments.dat appears corrupted or unreadable. Starting with empty enrollments.");
        all_ok = 0;
    }
    if (!load_binary_array(FILE_ATTENDANCE, MAGIC_ATTENDANCE,
                           (void **)&state->attendance, &state->attendance_count,
                           &state->attendance_cap, sizeof(AttendanceRecord))) {
        ui_print_warning("attendance.dat appears corrupted or unreadable. Starting with empty attendance.");
        all_ok = 0;
    }
    if (!load_binary_array(FILE_USERS, MAGIC_USERS,
                           (void **)&state->users, &state->user_count,
                           &state->user_cap, sizeof(UserAccount))) {
        ui_print_warning("users.dat appears corrupted or unreadable. Starting with empty users.");
        all_ok = 0;
    }
    if (!load_binary_array(FILE_OD_REQUESTS, MAGIC_OD_REQUESTS,
                           (void **)&state->od_requests, &state->od_request_count,
                           &state->od_request_cap, sizeof(ODRequest))) {
        ui_print_warning("od_requests.dat appears corrupted or unreadable. Starting with empty OD requests.");
        all_ok = 0;
    }

    SystemSettings *loaded_settings = NULL;
    size_t scount = 0, scap = 0;
    if (load_binary_array(FILE_SETTINGS, MAGIC_SETTINGS,
                          (void **)&loaded_settings, &scount, &scap, sizeof(SystemSettings))) {
        if (loaded_settings && scount == 1) {
            state->settings = *loaded_settings;
        }
        free(loaded_settings);
    } else {
        ui_print_warning("settings.dat appears corrupted. Using default institutional settings.");
        init_default_settings(&state->settings);
        all_ok = 0;
    }

    int max_id = 0;
    for (size_t i = 0; i < state->attendance_count; ++i) {
        if (state->attendance[i].id > max_id) {
            max_id = state->attendance[i].id;
        }
    }
    state->next_attendance_id = max_id + 1;

    int max_od_id = 0;
    for (size_t i = 0; i < state->od_request_count; ++i) {
        if (state->od_requests[i].id > max_od_id) {
            max_od_id = state->od_requests[i].id;
        }
    }
    state->next_od_request_id = max_od_id + 1;

    return all_ok;
}

int storage_create_backup(const AppState *state) {
    ensure_storage_dirs();
    int ok = 1;
    ok &= save_binary_array("data/backups/students.bak", MAGIC_STUDENTS,
                            state->students, sizeof(Student), state->student_count);
    ok &= save_binary_array("data/backups/subjects.bak", MAGIC_SUBJECTS,
                            state->subjects, sizeof(Subject), state->subject_count);
    ok &= save_binary_array("data/backups/enrollments.bak", MAGIC_ENROLLMENTS,
                            state->enrollments, sizeof(Enrollment), state->enrollment_count);
    ok &= save_binary_array("data/backups/attendance.bak", MAGIC_ATTENDANCE,
                            state->attendance, sizeof(AttendanceRecord), state->attendance_count);
    ok &= save_binary_array("data/backups/settings.bak", MAGIC_SETTINGS,
                            &state->settings, sizeof(SystemSettings), 1);
    ok &= save_binary_array("data/backups/users.bak", MAGIC_USERS,
                            state->users, sizeof(UserAccount), state->user_count);
    return ok;
}

int storage_restore_backup(AppState *state) {
    AppState temp;
    app_state_init(&temp);

    int ok = 1;
    ok &= load_binary_array("data/backups/students.bak", MAGIC_STUDENTS,
                            (void **)&temp.students, &temp.student_count,
                            &temp.student_cap, sizeof(Student));
    ok &= load_binary_array("data/backups/subjects.bak", MAGIC_SUBJECTS,
                            (void **)&temp.subjects, &temp.subject_count,
                            &temp.subject_cap, sizeof(Subject));
    ok &= load_binary_array("data/backups/enrollments.bak", MAGIC_ENROLLMENTS,
                            (void **)&temp.enrollments, &temp.enrollment_count,
                            &temp.enrollment_cap, sizeof(Enrollment));
    ok &= load_binary_array("data/backups/attendance.bak", MAGIC_ATTENDANCE,
                            (void **)&temp.attendance, &temp.attendance_count,
                            &temp.attendance_cap, sizeof(AttendanceRecord));
    ok &= load_binary_array("data/backups/users.bak", MAGIC_USERS,
                            (void **)&temp.users, &temp.user_count,
                            &temp.user_cap, sizeof(UserAccount));

    SystemSettings *loaded_settings = NULL;
    size_t scount = 0, scap = 0;
    if (load_binary_array("data/backups/settings.bak", MAGIC_SETTINGS,
                          (void **)&loaded_settings, &scount, &scap, sizeof(SystemSettings)) &&
        loaded_settings && scount == 1) {
        temp.settings = *loaded_settings;
        free(loaded_settings);
    } else {
        free(loaded_settings);
        temp.settings = state->settings;
    }

    if (!ok || (temp.student_count == 0 && temp.subject_count == 0 && temp.attendance_count == 0)) {
        app_state_free(&temp);
        return 0;
    }

    int max_id = 0;
    for (size_t i = 0; i < temp.attendance_count; ++i) {
        if (temp.attendance[i].id > max_id) max_id = temp.attendance[i].id;
    }
    temp.next_attendance_id = max_id + 1;

    app_state_free(state);
    *state = temp;
    storage_save_all(state);
    return 1;
}

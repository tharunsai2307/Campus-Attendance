#include "analytics.h"
#include "attendance.h"
#include "common.h"
#include "eligibility.h"
#include "reports.h"
#include "storage.h"
#include "student.h"
#include "subject.h"
#include "utils.h"

#include <stdio.h>

static void settings_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("System Settings & Data Safeguards");
        printf("1. Minimum Attendance Requirement   : %.1f%%\n", state->settings.min_attendance_pct);
        printf("2. Safe Margin Above Threshold      : +%.1f%% (>= %.1f%% is SAFE)\n",
               state->settings.safe_margin_pct,
               state->settings.min_attendance_pct + state->settings.safe_margin_pct);
        printf("3. Warning Margin Below Threshold   : -%.1f%% (< %.1f%% is CRITICAL)\n",
               state->settings.warning_below_margin_pct,
               state->settings.min_attendance_pct - state->settings.warning_below_margin_pct);
        printf("4. On-Duty (OD) Attendance Policy   : %s\n",
               eligibility_od_policy_label(state->settings.od_policy));
        printf("5. Default Planned Classes/Subject  : %d\n", state->settings.default_planned_classes);
        printf("6. Terminal Colors                  : %s\n",
               state->settings.use_colors ? "Enabled" : "Disabled (Plain Text)");
        printf("7. Create Manual Data Backup (data/backups/)\n");
        printf("8. Restore Data from Backup\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Enter choice: ", 0, 8, &choice)) return;

        switch (choice) {
            case 1:
                if (read_double_range("New Minimum Attendance % (10.0 - 100.0): ",
                                      10.0, 100.0, &state->settings.min_attendance_pct)) {
                    storage_save_settings(state);
                    ui_print_success("Minimum attendance threshold updated.");
                }
                break;
            case 2:
                if (read_double_range("New Safe Margin % (0.0 - 40.0): ",
                                      0.0, 40.0, &state->settings.safe_margin_pct)) {
                    storage_save_settings(state);
                    ui_print_success("Safe margin updated.");
                }
                break;
            case 3:
                if (read_double_range("New Warning Below Margin % (0.0 - 40.0): ",
                                      0.0, 40.0, &state->settings.warning_below_margin_pct)) {
                    storage_save_settings(state);
                    ui_print_success("Warning margin updated.");
                }
                break;
            case 4: {
                printf("\nSelect On-Duty Policy:\n");
                printf("  0. Count On-Duty as Present\n");
                printf("  1. Exclude On-Duty from Total Conducted\n");
                printf("  2. Count On-Duty as Absent (Strict)\n");
                int pol = 0;
                if (read_int_range("Policy (0-2): ", 0, 2, &pol)) {
                    state->settings.od_policy = (OnDutyPolicy)pol;
                    storage_save_settings(state);
                    ui_print_success("On-Duty policy updated.");
                }
                break;
            }
            case 5:
                if (read_int_range("Default Planned Classes (1-300): ",
                                   1, 300, &state->settings.default_planned_classes)) {
                    storage_save_settings(state);
                    ui_print_success("Default planned classes updated.");
                }
                break;
            case 6:
                state->settings.use_colors = !state->settings.use_colors;
                ui_set_colors_enabled(state->settings.use_colors);
                storage_save_settings(state);
                ui_print_success("Terminal color preference updated.");
                break;
            case 7:
                if (storage_create_backup(state)) {
                    ui_print_success("Backup created in data/backups/.");
                } else {
                    ui_print_error("Failed to create backup.");
                }
                break;
            case 8:
                if (read_confirm("Restore all data from data/backups/? Current unsaved/new data will be replaced.")) {
                    if (storage_restore_backup(state)) {
                        ui_print_success("Data restored from backup.");
                    } else {
                        ui_print_error("No valid backup found to restore.");
                    }
                }
                break;
            case 0:
                break;
        }
        if (choice != 0) pause_screen();
    }
}

int main(void) {
    AppState state;
    app_state_init(&state);
    storage_load_all(&state);
    ui_init(state.settings.use_colors);

    ui_print_banner(APP_NAME, "Academic Attendance Management, Eligibility & Risk Analytics (C11)");
    printf("Loaded: %zu student(s), %zu subject(s), %zu enrollment(s), %zu attendance record(s).\n",
           state.student_count, state.subject_count,
           state.enrollment_count, state.attendance_count);

    int choice = -1;
    while (choice != 10) {
        ui_print_header("Main Menu");
        printf("  1. Student Management\n");
        printf("  2. Subject Management\n");
        printf("  3. Attendance Management\n");
        printf("  4. Eligibility Analysis\n");
        printf("  5. Attendance Recovery Calculator\n");
        printf("  6. Attendance Risk Analysis\n");
        printf("  7. Academic Analytics\n");
        printf("  8. Reports and CSV Export\n");
        printf("  9. Settings\n");
        printf(" 10. Exit\n");

        if (!read_int_range("\nSelect an option (1-10): ", 1, 10, &choice)) {
            break;
        }

        switch (choice) {
            case 1: student_menu(&state); break;
            case 2: subject_menu(&state); break;
            case 3: attendance_menu(&state); break;
            case 4: eligibility_menu(&state); break;
            case 5: recovery_menu(&state); break;
            case 6: risk_menu(&state); break;
            case 7: analytics_menu(&state); break;
            case 8: reports_menu(&state); break;
            case 9: settings_menu(&state); break;
            case 10:
                if (storage_save_all(&state)) {
                    ui_print_success("All data saved safely. Goodbye!");
                } else {
                    ui_print_warning("Exited, but some data files could not be saved.");
                }
                break;
        }
    }

    app_state_free(&state);
    return 0;
}

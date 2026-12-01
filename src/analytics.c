#include "analytics.h"
#include "eligibility.h"
#include "student.h"
#include "subject.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void analytics_show_overview(const AppState *state) {
    ui_print_header("Campus Academic Attendance Overview");
    printf("Total Registered Students : %zu\n", state->student_count);
    printf("Total Subjects            : %zu\n", state->subject_count);
    printf("Total Subject Enrollments : %zu\n", state->enrollment_count);
    printf("Total Attendance Records  : %zu\n", state->attendance_count);

    if (state->student_count == 0) {
        ui_print_info("No student data to analyze.");
        return;
    }

    int eligible_students = 0;
    int safe_cnt = 0, warn_cnt = 0, crit_cnt = 0, inelig_cnt = 0;
    double sum_pct = 0.0;
    int students_with_data = 0;

    const Student *best_st = NULL, *worst_st = NULL;
    double best_pct = -1.0, worst_pct = 101.0;

    for (size_t i = 0; i < state->student_count; ++i) {
        const Student *st = &state->students[i];
        int att = 0, cond = 0, rem = 0;
        double pct = 0.0;
        RiskLevel risk = RISK_SAFE;
        if (eligibility_calculate_student_overall(state, st->id, &att, &cond, &rem, &pct, &risk)) {
            students_with_data++;
            sum_pct += pct;
            if (pct + 1e-9 >= state->settings.min_attendance_pct) eligible_students++;
            if (risk == RISK_SAFE) safe_cnt++;
            else if (risk == RISK_WARNING) warn_cnt++;
            else if (risk == RISK_CRITICAL) crit_cnt++;
            else if (risk == RISK_INELIGIBLE) inelig_cnt++;

            if (pct > best_pct) { best_pct = pct; best_st = st; }
            if (pct < worst_pct) { worst_pct = pct; worst_st = st; }
        }
    }

    printf("\nOverall Attendance Statistics (across %d students with records):\n",
           students_with_data);
    ui_print_divider('-', 62);
    if (students_with_data > 0) {
        printf("  Campus Average Attendance : %.2f%%\n", sum_pct / students_with_data);
        printf("  Eligible (>= %.1f%%)      : %d\n", state->settings.min_attendance_pct, eligible_students);
        printf("  Risk Breakdown (Overall)  : SAFE=%d | WARNING=%d | CRITICAL=%d | INELIGIBLE=%d\n",
               safe_cnt, warn_cnt, crit_cnt, inelig_cnt);
        if (best_st) {
            printf("  Highest Attendance        : %s (%s) - %.2f%%\n",
                   best_st->name, best_st->id, best_pct);
        }
        if (worst_st) {
            printf("  Lowest Attendance         : %s (%s) - %.2f%%\n",
                   worst_st->name, worst_st->id, worst_pct);
        }
    } else {
        ui_print_info("No attendance records recorded yet.");
    }
}

void analytics_show_subject_comparison(const AppState *state) {
    ui_print_header("Subject-Wise Attendance Comparison");
    if (state->subject_count == 0) {
        ui_print_info("No subjects available.");
        return;
    }

    printf("\n%-8s %-26s %8s %9s %9s %8s\n",
           "Code", "Subject Name", "Enrolled", "Avg Pct%", "Eligible", "At-Risk");
    ui_print_divider('-', 74);

    for (size_t i = 0; i < state->subject_count; ++i) {
        const Subject *sub = &state->subjects[i];
        int enrolled = 0, with_data = 0, elig = 0, at_risk = 0;
        double sum_pct = 0.0;

        for (size_t j = 0; j < state->enrollment_count; ++j) {
            if (str_casecmp_local(state->enrollments[j].subject_code, sub->code) != 0) continue;
            enrolled++;
            SubjectEligibility se;
            if (eligibility_calculate_subject(state, state->enrollments[j].student_id,
                                              sub->code, &se) && se.has_data) {
                with_data++;
                sum_pct += se.current_pct;
                if (se.is_eligible) elig++;
                if (se.risk_level != RISK_SAFE) at_risk++;
            }
        }

        if (with_data > 0) {
            printf("%-8s %-26.26s %8d %8.2f%% %9d %8d\n",
                   sub->code, sub->name, enrolled, sum_pct / with_data, elig, at_risk);
        } else {
            printf("%-8s %-26.26s %8d %9s %9d %8d\n",
                   sub->code, sub->name, enrolled, "N/A", 0, 0);
        }
    }
}

void analytics_show_department_stats(const AppState *state) {
    ui_print_header("Department-Wise Attendance Analytics");
    if (state->student_count == 0) {
        ui_print_info("No students registered.");
        return;
    }

    char depts[64][MAX_DEPT_LEN];
    int dept_count = 0;

    for (size_t i = 0; i < state->student_count; ++i) {
        int found = 0;
        for (int d = 0; d < dept_count; ++d) {
            if (str_casecmp_local(depts[d], state->students[i].department) == 0) {
                found = 1;
                break;
            }
        }
        if (!found && dept_count < 64) {
            snprintf(depts[dept_count++], MAX_DEPT_LEN, "%s", state->students[i].department);
        }
    }

    printf("\n%-12s %10s %12s %10s\n", "Department", "Students", "Avg Pct%", "Eligible");
    ui_print_divider('-', 50);

    for (int d = 0; d < dept_count; ++d) {
        int total_st = 0, with_data = 0, elig = 0;
        double sum_pct = 0.0;
        for (size_t i = 0; i < state->student_count; ++i) {
            if (str_casecmp_local(state->students[i].department, depts[d]) != 0) continue;
            total_st++;
            int att = 0, cond = 0, rem = 0;
            double pct = 0.0;
            RiskLevel r = RISK_SAFE;
            if (eligibility_calculate_student_overall(state, state->students[i].id,
                                                      &att, &cond, &rem, &pct, &r)) {
                with_data++;
                sum_pct += pct;
                if (pct + 1e-9 >= state->settings.min_attendance_pct) elig++;
            }
        }
        if (with_data > 0) {
            printf("%-12s %10d %11.2f%% %10d\n", depts[d], total_st, sum_pct / with_data, elig);
        } else {
            printf("%-12s %10d %12s %10d\n", depts[d], total_st, "N/A", 0);
        }
    }
}

void analytics_show_distribution(const AppState *state) {
    ui_print_header("Attendance Distribution Summary (Overall)");
    int buckets[5] = {0}; /* <50, 50-64, 65-74, 75-84, >=85 */
    int total = 0;

    for (size_t i = 0; i < state->student_count; ++i) {
        int att = 0, cond = 0, rem = 0;
        double pct = 0.0;
        RiskLevel r = RISK_SAFE;
        if (eligibility_calculate_student_overall(state, state->students[i].id,
                                                  &att, &cond, &rem, &pct, &r)) {
            total++;
            if (pct >= 85.0) buckets[4]++;
            else if (pct >= 75.0) buckets[3]++;
            else if (pct >= 65.0) buckets[2]++;
            else if (pct >= 50.0) buckets[1]++;
            else buckets[0]++;
        }
    }

    if (total == 0) {
        ui_print_info("No attendance records available.");
        return;
    }

    const char *labels[5] = {
        "Below 50%  ",
        "50% - 64%  ",
        "65% - 74%  ",
        "75% - 84%  ",
        "85% - 100% "
    };

    for (int b = 4; b >= 0; --b) {
        printf("  %s | %3d student(s) | ", labels[b], buckets[b]);
        int bar = (buckets[b] * 25) / total;
        if (buckets[b] > 0 && bar == 0) bar = 1;
        for (int k = 0; k < bar; ++k) putchar('#');
        putchar('\n');
    }
}

void analytics_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("Module 7: Academic Analytics");
        printf("1. Campus Overview & Top/Bottom Attendance\n");
        printf("2. Subject-Wise Attendance Comparison\n");
        printf("3. Department-Wise Attendance Statistics\n");
        printf("4. Attendance Distribution Summary\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Enter choice: ", 0, 4, &choice)) return;

        switch (choice) {
            case 1: analytics_show_overview(state); pause_screen(); break;
            case 2: analytics_show_subject_comparison(state); pause_screen(); break;
            case 3: analytics_show_department_stats(state); pause_screen(); break;
            case 4: analytics_show_distribution(state); pause_screen(); break;
            case 0: break;
        }
    }
}

#include "reports.h"
#include "analytics.h"
#include "eligibility.h"
#include "student.h"
#include "subject.h"
#include "utils.h"

#include <stdio.h>
#include <string.h>

static FILE *open_csv_report(const char *prefix, char *out_path, size_t path_size) {
    ensure_directory(REPORTS_DIR);
    char ts[32];
    get_current_timestamp(ts, sizeof(ts));
    snprintf(out_path, path_size, "%s/%s_%s.csv", REPORTS_DIR, prefix, ts);
    FILE *fp = fopen(out_path, "w");
    if (!fp) {
        ui_print_error("Unable to create CSV file in reports/ directory.");
    }
    return fp;
}

static void write_csv_escaped(FILE *fp, const char *str) {
    fputc('"', fp);
    if (str) {
        for (const char *p = str; *p; ++p) {
            if (*p == '"') fputc('"', fp);
            fputc(*p, fp);
        }
    }
    fputc('"', fp);
}

void report_individual_student(const AppState *state, int export_csv) {
    ui_print_header("Individual Student Attendance Report");
    char sid[MAX_ID_LEN];
    if (!read_nonempty_string("Enter Student ID: ", sid, sizeof(sid))) return;
    str_to_upper(sid);

    const Student *st = student_find_by_id(state, sid);
    if (!st) {
        ui_print_error("Student not found.");
        return;
    }

    char today[16];
    get_current_date(today, sizeof(today));
    printf("\nReport Date: %s\n", today);
    printf("Student: %s (%s) | Dept: %s | Year %d | Sem %d | Sec %s\n",
           st->name, st->id, st->department, st->year, st->semester, st->section);
    printf("Email: %s\n", st->email);
    ui_print_divider('-', 88);
    printf("%-8s %-24s %5s %5s %5s %6s %6s %7s %-11s\n",
           "Code", "Subject", "Pres", "Abs", "OD", "Att", "Cond", "Pct%", "Risk");
    ui_print_divider('-', 88);

    FILE *csv = NULL;
    char csv_path[MAX_PATH_LEN];
    if (export_csv) {
        char prefix[64];
        snprintf(prefix, sizeof(prefix), "student_%s", st->id);
        csv = open_csv_report(prefix, csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,StudentID,StudentName,Department,Semester,SubjectCode,SubjectName,Present,Absent,OnDuty,EffectiveAttended,EffectiveConducted,Percentage,MaxPossiblePct,RiskLevel,Eligible\n");
        }
    }

    int count = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].student_id, st->id) != 0) continue;
        const Subject *sub = subject_find_by_code(state, state->enrollments[i].subject_code);
        SubjectEligibility se;
        if (!eligibility_calculate_subject(state, st->id, state->enrollments[i].subject_code, &se)) continue;
        count++;

        printf("%-8s %-24.24s %5d %5d %5d %6d %6d %6.2f%% %-11s\n",
               se.subject_code, sub ? sub->name : "",
               se.present_count, se.absent_count, se.on_duty_count,
               se.attended_effective, se.conducted_effective,
               se.current_pct, eligibility_risk_label(se.risk_level));

        if (csv) {
            fprintf(csv, "%s,", today);
            write_csv_escaped(csv, st->id); fputc(',', csv);
            write_csv_escaped(csv, st->name); fputc(',', csv);
            write_csv_escaped(csv, st->department);
            fprintf(csv, ",%d,", st->semester);
            write_csv_escaped(csv, se.subject_code); fputc(',', csv);
            write_csv_escaped(csv, sub ? sub->name : "");
            fprintf(csv, ",%d,%d,%d,%d,%d,%.2f,%.2f,%s,%s\n",
                    se.present_count, se.absent_count, se.on_duty_count,
                    se.attended_effective, se.conducted_effective,
                    se.current_pct, se.max_possible_pct,
                    eligibility_risk_label(se.risk_level),
                    se.is_eligible ? "YES" : "NO");
        }
    }

    if (count == 0) ui_print_info("No enrolled subjects found.");
    if (csv) {
        fclose(csv);
        char msg[300];
        snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
        ui_print_success(msg);
    }
}

void report_subject_wise(const AppState *state, int export_csv) {
    ui_print_header("Subject-Wise Student Attendance Report");
    char code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) return;
    str_to_upper(code);

    const Subject *sub = subject_find_by_code(state, code);
    if (!sub) {
        ui_print_error("Subject not found.");
        return;
    }

    char today[16];
    get_current_date(today, sizeof(today));
    printf("\nReport Date: %s | Subject: %s - %s (Faculty: %s)\n",
           today, sub->code, sub->name, sub->faculty);
    ui_print_divider('-', 86);
    printf("%-10s %-22s %-6s %6s %6s %7s %7s %-11s\n",
           "StudID", "Name", "Dept", "Att", "Cond", "Pct%", "Need", "Status");
    ui_print_divider('-', 86);

    FILE *csv = NULL;
    char csv_path[MAX_PATH_LEN];
    if (export_csv) {
        char prefix[64];
        snprintf(prefix, sizeof(prefix), "subject_%s", sub->code);
        csv = open_csv_report(prefix, csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,SubjectCode,SubjectName,StudentID,StudentName,Department,Attended,Conducted,Percentage,ClassesNeeded,RiskLevel,Eligible\n");
        }
    }

    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].subject_code, sub->code) != 0) continue;
        const Student *st = student_find_by_id(state, state->enrollments[i].student_id);
        SubjectEligibility se;
        if (!st || !eligibility_calculate_subject(state, st->id, sub->code, &se)) continue;

        printf("%-10s %-22.22s %-6s %6d %6d %6.2f%% %7d %-11s\n",
               st->id, st->name, st->department,
               se.attended_effective, se.conducted_effective,
               se.current_pct, se.is_recoverable ? se.classes_needed : -1,
               eligibility_risk_label(se.risk_level));

        if (csv) {
            fprintf(csv, "%s,", today);
            write_csv_escaped(csv, sub->code); fputc(',', csv);
            write_csv_escaped(csv, sub->name); fputc(',', csv);
            write_csv_escaped(csv, st->id); fputc(',', csv);
            write_csv_escaped(csv, st->name); fputc(',', csv);
            write_csv_escaped(csv, st->department);
            fprintf(csv, ",%d,%d,%.2f,%d,%s,%s\n",
                    se.attended_effective, se.conducted_effective,
                    se.current_pct, se.is_recoverable ? se.classes_needed : -1,
                    eligibility_risk_label(se.risk_level),
                    se.is_eligible ? "YES" : "NO");
        }
    }

    if (csv) {
        fclose(csv);
        char msg[300];
        snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
        ui_print_success(msg);
    }
}

void report_department(const AppState *state, int export_csv) {
    ui_print_header("Department Attendance Report");
    char dept[MAX_DEPT_LEN];
    if (!read_nonempty_string("Enter Department (e.g., CSE): ", dept, sizeof(dept))) return;
    str_to_upper(dept);

    char today[16];
    get_current_date(today, sizeof(today));
    printf("\nReport Date: %s | Department: %s\n", today, dept);
    ui_print_divider('-', 80);
    printf("%-10s %-22s %-4s %-4s %6s %6s %7s %-11s\n",
           "StudID", "Name", "Sem", "Sec", "Att", "Cond", "Pct%", "Risk");
    ui_print_divider('-', 80);

    FILE *csv = NULL;
    char csv_path[MAX_PATH_LEN];
    if (export_csv) {
        char prefix[64];
        snprintf(prefix, sizeof(prefix), "department_%s", dept);
        csv = open_csv_report(prefix, csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,Department,StudentID,StudentName,Semester,Section,OverallAttended,OverallConducted,OverallPct,RiskLevel\n");
        }
    }

    int count = 0;
    for (size_t i = 0; i < state->student_count; ++i) {
        const Student *st = &state->students[i];
        if (str_casecmp_local(st->department, dept) != 0) continue;
        count++;
        int att = 0, cond = 0, rem = 0;
        double pct = 0.0;
        RiskLevel r = RISK_SAFE;
        eligibility_calculate_student_overall(state, st->id, &att, &cond, &rem, &pct, &r);

        printf("%-10s %-22.22s %-4d %-4s %6d %6d %6.2f%% %-11s\n",
               st->id, st->name, st->semester, st->section, att, cond, pct,
               eligibility_risk_label(r));

        if (csv) {
            fprintf(csv, "%s,", today);
            write_csv_escaped(csv, st->department); fputc(',', csv);
            write_csv_escaped(csv, st->id); fputc(',', csv);
            write_csv_escaped(csv, st->name);
            fprintf(csv, ",%d,", st->semester);
            write_csv_escaped(csv, st->section);
            fprintf(csv, ",%d,%d,%.2f,%s\n", att, cond, pct, eligibility_risk_label(r));
        }
    }

    if (count == 0) ui_print_warning("No students found in this department.");
    if (csv) {
        fclose(csv);
        char msg[300];
        snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
        ui_print_success(msg);
    }
}

void report_eligibility(const AppState *state, int export_csv) {
    ui_print_header("Full Eligibility Report");
    char today[16];
    get_current_date(today, sizeof(today));
    printf("Report Date: %s | Minimum Threshold: %.1f%%\n", today, state->settings.min_attendance_pct);
    ui_print_divider('-', 90);
    printf("%-10s %-20s %-8s %6s %6s %7s %-12s %s\n",
           "StudID", "Student Name", "Subj", "Att", "Cond", "Pct%", "Eligible", "Classification");
    ui_print_divider('-', 90);

    FILE *csv = NULL;
    char csv_path[MAX_PATH_LEN];
    if (export_csv) {
        csv = open_csv_report("eligibility_report", csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,StudentID,StudentName,Department,SubjectCode,Attended,Conducted,Percentage,Eligible,RiskLevel,Explanation\n");
        }
    }

    for (size_t i = 0; i < state->enrollment_count; ++i) {
        const Enrollment *e = &state->enrollments[i];
        const Student *st = student_find_by_id(state, e->student_id);
        SubjectEligibility se;
        if (!st || !eligibility_calculate_subject(state, e->student_id, e->subject_code, &se)) continue;

        printf("%-10s %-20.20s %-8s %6d %6d %6.2f%% %-12s %s\n",
               st->id, st->name, se.subject_code,
               se.attended_effective, se.conducted_effective, se.current_pct,
               se.is_eligible ? "YES" : "NO", eligibility_risk_label(se.risk_level));

        if (csv) {
            fprintf(csv, "%s,", today);
            write_csv_escaped(csv, st->id); fputc(',', csv);
            write_csv_escaped(csv, st->name); fputc(',', csv);
            write_csv_escaped(csv, st->department); fputc(',', csv);
            write_csv_escaped(csv, se.subject_code);
            fprintf(csv, ",%d,%d,%.2f,%s,%s,",
                    se.attended_effective, se.conducted_effective, se.current_pct,
                    se.is_eligible ? "YES" : "NO", eligibility_risk_label(se.risk_level));
            write_csv_escaped(csv, se.explanation);
            fputc('\n', csv);
        }
    }

    if (csv) {
        fclose(csv);
        char msg[300];
        snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
        ui_print_success(msg);
    }
}

void report_risk(const AppState *state, int export_csv) {
    ui_print_header("Attendance Risk Report (At-Risk, Critical & Ineligible)");
    char today[16];
    get_current_date(today, sizeof(today));
    printf("Report Date: %s\n", today);
    ui_print_divider('-', 90);
    printf("%-10s %-20s %-8s %7s %7s %-11s %s\n",
           "StudID", "Student Name", "Subj", "Pct%", "Max%", "Risk", "Details");
    ui_print_divider('-', 90);

    FILE *csv = NULL;
    char csv_path[MAX_PATH_LEN];
    if (export_csv) {
        csv = open_csv_report("risk_report", csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,StudentID,StudentName,SubjectCode,CurrentPct,MaxPossiblePct,RiskLevel,Explanation\n");
        }
    }

    int flagged = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        const Enrollment *e = &state->enrollments[i];
        const Student *st = student_find_by_id(state, e->student_id);
        SubjectEligibility se;
        if (!st || !eligibility_calculate_subject(state, e->student_id, e->subject_code, &se)) continue;
        if (se.risk_level == RISK_SAFE) continue;
        flagged++;

        printf("%-10s %-20.20s %-8s %6.2f%% %6.2f%% %-11s %.30s\n",
               st->id, st->name, se.subject_code, se.current_pct, se.max_possible_pct,
               eligibility_risk_label(se.risk_level), se.explanation);

        if (csv) {
            fprintf(csv, "%s,", today);
            write_csv_escaped(csv, st->id); fputc(',', csv);
            write_csv_escaped(csv, st->name); fputc(',', csv);
            write_csv_escaped(csv, se.subject_code);
            fprintf(csv, ",%.2f,%.2f,%s,", se.current_pct, se.max_possible_pct,
                    eligibility_risk_label(se.risk_level));
            write_csv_escaped(csv, se.explanation);
            fputc('\n', csv);
        }
    }

    if (flagged == 0) ui_print_success("No students flagged as Warning, Critical, or Ineligible.");
    if (csv) {
        fclose(csv);
        char msg[300];
        snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
        ui_print_success(msg);
    }
}

void report_recovery(const AppState *state, int export_csv) {
    ui_print_header("Attendance Recovery Report");
    char today[16];
    get_current_date(today, sizeof(today));
    printf("Report Date: %s | Threshold: %.1f%%\n", today, state->settings.min_attendance_pct);
    ui_print_divider('-', 92);
    printf("%-10s %-18s %-8s %6s %6s %5s %7s %7s %7s\n",
           "StudID", "Name", "Subj", "Att", "Cond", "Rem", "Pct%", "Need", "Skips");
    ui_print_divider('-', 92);

    FILE *csv = NULL;
    char csv_path[MAX_PATH_LEN];
    if (export_csv) {
        csv = open_csv_report("recovery_report", csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,StudentID,StudentName,SubjectCode,Attended,Conducted,Remaining,CurrentPct,MaxPossiblePct,ClassesNeeded,SafeSkipsLeft,Recoverable\n");
        }
    }

    for (size_t i = 0; i < state->enrollment_count; ++i) {
        const Enrollment *e = &state->enrollments[i];
        const Student *st = student_find_by_id(state, e->student_id);
        SubjectEligibility se;
        if (!st || !eligibility_calculate_subject(state, e->student_id, e->subject_code, &se)) continue;

        printf("%-10s %-18.18s %-8s %6d %6d %5d %6.2f%% %7d %7d\n",
               st->id, st->name, se.subject_code,
               se.attended_effective, se.conducted_effective, se.remaining_classes,
               se.current_pct, se.is_recoverable ? se.classes_needed : -1, se.safe_skips_left);

        if (csv) {
            fprintf(csv, "%s,", today);
            write_csv_escaped(csv, st->id); fputc(',', csv);
            write_csv_escaped(csv, st->name); fputc(',', csv);
            write_csv_escaped(csv, se.subject_code);
            fprintf(csv, ",%d,%d,%d,%.2f,%.2f,%d,%d,%s\n",
                    se.attended_effective, se.conducted_effective, se.remaining_classes,
                    se.current_pct, se.max_possible_pct,
                    se.is_recoverable ? se.classes_needed : -1, se.safe_skips_left,
                    se.is_recoverable ? "YES" : "NO");
        }
    }

    if (csv) {
        fclose(csv);
        char msg[300];
        snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
        ui_print_success(msg);
    }
}

void report_class_summary(const AppState *state, int export_csv) {
    ui_print_header("Class Summary Report");
    char today[16];
    get_current_date(today, sizeof(today));
    printf("Report Date: %s\n", today);
    analytics_show_overview(state);
    analytics_show_subject_comparison(state);

    if (export_csv) {
        char csv_path[MAX_PATH_LEN];
        FILE *csv = open_csv_report("class_summary", csv_path, sizeof(csv_path));
        if (csv) {
            fprintf(csv, "ReportDate,StudentID,StudentName,Department,Year,Semester,Section,OverallAttended,OverallConducted,OverallPct,OverallRisk\n");
            for (size_t i = 0; i < state->student_count; ++i) {
                const Student *st = &state->students[i];
                int att = 0, cond = 0, rem = 0;
                double pct = 0.0;
                RiskLevel r = RISK_SAFE;
                eligibility_calculate_student_overall(state, st->id, &att, &cond, &rem, &pct, &r);
                fprintf(csv, "%s,", today);
                write_csv_escaped(csv, st->id); fputc(',', csv);
                write_csv_escaped(csv, st->name); fputc(',', csv);
                write_csv_escaped(csv, st->department);
                fprintf(csv, ",%d,%d,", st->year, st->semester);
                write_csv_escaped(csv, st->section);
                fprintf(csv, ",%d,%d,%.2f,%s\n", att, cond, pct, eligibility_risk_label(r));
            }
            fclose(csv);
            char msg[300];
            snprintf(msg, sizeof(msg), "CSV exported to %s", csv_path);
            ui_print_success(msg);
        }
    }
}

void reports_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("Module 8: Reports and CSV Export");
        printf("1. Individual Student Attendance Report\n");
        printf("2. Subject-Wise Student Report\n");
        printf("3. Department Report\n");
        printf("4. Full Eligibility Report\n");
        printf("5. Risk Report (Warning / Critical / Ineligible)\n");
        printf("6. Attendance Recovery Report\n");
        printf("7. Class Summary Report\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Select report: ", 0, 7, &choice)) return;
        if (choice == 0) break;

        int export_csv = read_confirm("Also export this report to CSV in reports/?");

        switch (choice) {
            case 1: report_individual_student(state, export_csv); break;
            case 2: report_subject_wise(state, export_csv); break;
            case 3: report_department(state, export_csv); break;
            case 4: report_eligibility(state, export_csv); break;
            case 5: report_risk(state, export_csv); break;
            case 6: report_recovery(state, export_csv); break;
            case 7: report_class_summary(state, export_csv); break;
        }
        pause_screen();
    }
}

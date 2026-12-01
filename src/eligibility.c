#include "eligibility.h"
#include "student.h"
#include "subject.h"
#include "utils.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const char *eligibility_risk_label(RiskLevel level) {
    switch (level) {
        case RISK_SAFE:       return "SAFE";
        case RISK_WARNING:    return "WARNING";
        case RISK_CRITICAL:   return "CRITICAL";
        case RISK_INELIGIBLE: return "INELIGIBLE";
        default:              return "UNKNOWN";
    }
}

const char *eligibility_od_policy_label(OnDutyPolicy policy) {
    switch (policy) {
        case OD_COUNT_AS_PRESENT: return "Count On-Duty as Present";
        case OD_EXCUSED_NEUTRAL:  return "Exclude On-Duty from Total Conducted";
        case OD_COUNT_AS_ABSENT:  return "Count On-Duty as Absent (Strict)";
        default:                  return "Unknown Policy";
    }
}

int eligibility_calc_classes_needed(int attended, int conducted, double threshold_pct) {
    if (threshold_pct <= 0.0) return 0;
    if (conducted == 0) return 1;
    double current = 100.0 * (double)attended / (double)conducted;
    if (current + 1e-9 >= threshold_pct) return 0;
    if (threshold_pct >= 100.0) {
        return (attended == conducted) ? 0 : -1; /* Impossible if any class missed */
    }
    double t = threshold_pct / 100.0;
    double raw = (t * (double)conducted - (double)attended) / (1.0 - t);
    int k = (int)ceil(raw);
    if (k < 1) k = 1;
    while (k > 0 && 100.0 * (double)(attended + k - 1) / (double)(conducted + k - 1) + 1e-9 >= threshold_pct) {
        k--;
    }
    while (100.0 * (double)(attended + k) / (double)(conducted + k) + 1e-9 < threshold_pct) {
        k++;
    }
    return k;
}

int eligibility_calc_safe_skips(int attended, int conducted, double threshold_pct) {
    if (conducted == 0 || threshold_pct <= 0.0) return 0;
    double current = 100.0 * (double)attended / (double)conducted;
    if (current + 1e-9 < threshold_pct) return 0;
    double t = threshold_pct / 100.0;
    int s = (int)floor((double)attended / t - (double)conducted);
    if (s < 0) s = 0;
    while (100.0 * (double)attended / (double)(conducted + s + 1) + 1e-9 >= threshold_pct) {
        s++;
    }
    while (s > 0 && 100.0 * (double)attended / (double)(conducted + s) + 1e-9 < threshold_pct) {
        s--;
    }
    return s;
}

int eligibility_calculate_subject(const AppState *state, const char *student_id,
                                  const char *subject_code, SubjectEligibility *out) {
    if (!state || !student_id || !subject_code || !out) return 0;
    memset(out, 0, sizeof(*out));
    snprintf(out->student_id, sizeof(out->student_id), "%s", student_id);
    snprintf(out->subject_code, sizeof(out->subject_code), "%s", subject_code);

    const Subject *sub = subject_find_by_code(state, subject_code);
    if (!sub) return 0;

    for (size_t i = 0; i < state->attendance_count; ++i) {
        const AttendanceRecord *r = &state->attendance[i];
        if (str_casecmp_local(r->student_id, student_id) == 0 &&
            str_casecmp_local(r->subject_code, subject_code) == 0) {
            if (r->status == ATT_PRESENT) out->present_count++;
            else if (r->status == ATT_ABSENT) out->absent_count++;
            else if (r->status == ATT_ON_DUTY) out->on_duty_count++;
        }
    }

    out->total_records = out->present_count + out->absent_count + out->on_duty_count;
    out->planned_classes = sub->total_planned_classes;
    out->remaining_classes = out->planned_classes - out->total_records;
    if (out->remaining_classes < 0) out->remaining_classes = 0;

    switch (state->settings.od_policy) {
        case OD_COUNT_AS_PRESENT:
            out->attended_effective = out->present_count + out->on_duty_count;
            out->conducted_effective = out->total_records;
            break;
        case OD_EXCUSED_NEUTRAL:
            out->attended_effective = out->present_count;
            out->conducted_effective = out->present_count + out->absent_count;
            break;
        case OD_COUNT_AS_ABSENT:
            out->attended_effective = out->present_count;
            out->conducted_effective = out->total_records;
            break;
    }

    double thr = state->settings.min_attendance_pct;
    double safe_m = state->settings.safe_margin_pct;
    double warn_m = state->settings.warning_below_margin_pct;

    if (out->conducted_effective == 0) {
        out->has_data = 0;
        out->current_pct = 0.0;
        out->max_possible_pct = (out->remaining_classes > 0) ? 100.0 : 0.0;
        out->is_eligible = 1;
        out->is_recoverable = (out->remaining_classes > 0 || thr <= 0.0);
        out->risk_level = out->is_recoverable ? RISK_SAFE : RISK_INELIGIBLE;
        snprintf(out->explanation, sizeof(out->explanation),
                 "No conducted classes recorded yet (%d planned remaining).",
                 out->remaining_classes);
        return 1;
    }

    out->has_data = 1;
    out->current_pct = 100.0 * (double)out->attended_effective / (double)out->conducted_effective;

    int max_att = out->attended_effective + out->remaining_classes;
    int max_cond = out->conducted_effective + out->remaining_classes;
    out->max_possible_pct = (max_cond > 0) ? (100.0 * (double)max_att / (double)max_cond) : 0.0;

    out->is_eligible = (out->current_pct + 1e-9 >= thr);
    out->is_recoverable = (out->max_possible_pct + 1e-9 >= thr);
    out->classes_needed = eligibility_calc_classes_needed(out->attended_effective,
                                                          out->conducted_effective, thr);
    out->safe_skips_left = eligibility_calc_safe_skips(out->attended_effective,
                                                       out->conducted_effective, thr);

    if (!out->is_recoverable) {
        out->risk_level = RISK_INELIGIBLE;
        snprintf(out->explanation, sizeof(out->explanation),
                 "Ineligible: max achievable with %d remaining class(es) is %.2f%% (< %.1f%%).",
                 out->remaining_classes, out->max_possible_pct, thr);
    } else if (out->current_pct + 1e-9 >= thr + safe_m) {
        out->risk_level = RISK_SAFE;
        snprintf(out->explanation, sizeof(out->explanation),
                 "Eligible (Safe): comfortably above %.1f%%; can miss up to %d class(es).",
                 thr, out->safe_skips_left);
    } else if (out->current_pct + 1e-9 >= thr - warn_m) {
        out->risk_level = RISK_WARNING;
        if (out->is_eligible) {
            snprintf(out->explanation, sizeof(out->explanation),
                     "At Risk (Borderline): eligible now, can miss at most %d class(es).",
                     out->safe_skips_left);
        } else {
            snprintf(out->explanation, sizeof(out->explanation),
                     "At Risk (Recoverable): need %d consecutive class(es) (%d remaining).",
                     out->classes_needed, out->remaining_classes);
        }
    } else {
        out->risk_level = RISK_CRITICAL;
        snprintf(out->explanation, sizeof(out->explanation),
                 "Critical (Recoverable): need %d consecutive class(es) out of %d remaining.",
                 out->classes_needed, out->remaining_classes);
    }

    return 1;
}

int eligibility_calculate_student_overall(const AppState *state, const char *student_id,
                                          int *out_attended, int *out_conducted,
                                          int *out_remaining, double *out_pct,
                                          RiskLevel *out_risk) {
    int total_att = 0, total_cond = 0, total_rem = 0;
    int enrolled_subjects = 0;

    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].student_id, student_id) == 0) {
            SubjectEligibility se;
            if (eligibility_calculate_subject(state, student_id,
                                              state->enrollments[i].subject_code, &se)) {
                total_att += se.attended_effective;
                total_cond += se.conducted_effective;
                total_rem += se.remaining_classes;
                enrolled_subjects++;
            }
        }
    }

    if (out_attended) *out_attended = total_att;
    if (out_conducted) *out_conducted = total_cond;
    if (out_remaining) *out_remaining = total_rem;

    if (enrolled_subjects == 0 || total_cond == 0) {
        if (out_pct) *out_pct = 0.0;
        if (out_risk) *out_risk = RISK_SAFE;
        return 0;
    }

    double pct = 100.0 * (double)total_att / (double)total_cond;
    double max_pct = 100.0 * (double)(total_att + total_rem) / (double)(total_cond + total_rem);
    double thr = state->settings.min_attendance_pct;

    if (out_pct) *out_pct = pct;
    if (out_risk) {
        if (max_pct + 1e-9 < thr) *out_risk = RISK_INELIGIBLE;
        else if (pct + 1e-9 >= thr + state->settings.safe_margin_pct) *out_risk = RISK_SAFE;
        else if (pct + 1e-9 >= thr - state->settings.warning_below_margin_pct) *out_risk = RISK_WARNING;
        else *out_risk = RISK_CRITICAL;
    }
    return 1;
}

static const char *risk_color(RiskLevel r) {
    switch (r) {
        case RISK_SAFE:       return ui_color_green();
        case RISK_WARNING:    return ui_color_yellow();
        case RISK_CRITICAL:   return ui_color_red();
        case RISK_INELIGIBLE: return ui_color_red();
        default:              return ui_color_reset();
    }
}

static void print_student_eligibility_detail(const AppState *state, const Student *st) {
    printf("\nStudent: %s (%s) | Dept: %s | Sem %d Sec %s\n",
           st->name, st->id, st->department, st->semester, st->section);
    printf("Policy: Threshold %.1f%% | OD Policy: %s\n",
           state->settings.min_attendance_pct,
           eligibility_od_policy_label(state->settings.od_policy));
    ui_print_divider('-', 92);
    printf("%-8s %-22s %6s %6s %7s %7s %6s %-11s %s\n",
           "Subj", "Subject Name", "Att", "Cond", "Pct%", "Max%", "Need", "Risk", "Status");
    ui_print_divider('-', 92);

    int found = 0;
    for (size_t i = 0; i < state->enrollment_count; ++i) {
        if (str_casecmp_local(state->enrollments[i].student_id, st->id) != 0) continue;
        const Subject *sub = subject_find_by_code(state, state->enrollments[i].subject_code);
        SubjectEligibility se;
        if (!eligibility_calculate_subject(state, st->id, state->enrollments[i].subject_code, &se)) {
            continue;
        }
        found++;
        char pct_s[12], max_s[12], need_s[12];
        if (se.has_data) {
            snprintf(pct_s, sizeof(pct_s), "%.2f%%", se.current_pct);
            snprintf(max_s, sizeof(max_s), "%.2f%%", se.max_possible_pct);
            if (!se.is_recoverable) snprintf(need_s, sizeof(need_s), "N/A");
            else snprintf(need_s, sizeof(need_s), "%d", se.classes_needed);
        } else {
            snprintf(pct_s, sizeof(pct_s), "N/A");
            snprintf(max_s, sizeof(max_s), "100.0%%");
            snprintf(need_s, sizeof(need_s), "0");
        }

        printf("%-8s %-22.22s %6d %6d %7s %7s %6s %s%-11s%s %s\n",
               se.subject_code, sub ? sub->name : "",
               se.attended_effective, se.conducted_effective,
               pct_s, max_s, need_s,
               risk_color(se.risk_level), eligibility_risk_label(se.risk_level), ui_color_reset(),
               se.is_eligible ? "Eligible" : "Not Eligible");
        printf("         -> %s\n", se.explanation);
    }

    if (!found) {
        ui_print_info("Student is not enrolled in any subjects.");
    }
}

void eligibility_menu(AppState *state) {
    int choice = -1;
    while (choice != 0) {
        ui_print_header("Module 4: Eligibility Analyzer");
        printf("Current Threshold: %.1f%% | OD Policy: %s\n\n",
               state->settings.min_attendance_pct,
               eligibility_od_policy_label(state->settings.od_policy));
        printf("1. Analyze Individual Student (Subject-wise Eligibility)\n");
        printf("2. Analyze Subject-wise Eligibility (All Enrolled Students)\n");
        printf("3. Analyze All Students & Subjects Summary\n");
        printf("0. Return to Main Menu\n");

        if (!read_int_range("Enter choice: ", 0, 3, &choice)) return;
        if (choice == 0) break;

        if (choice == 1) {
            char sid[MAX_ID_LEN];
            if (!read_nonempty_string("Enter Student ID: ", sid, sizeof(sid))) continue;
            str_to_upper(sid);
            const Student *st = student_find_by_id(state, sid);
            if (!st) {
                ui_print_error("Student ID not found.");
            } else {
                print_student_eligibility_detail(state, st);
            }
            pause_screen();
        } else if (choice == 2) {
            char code[MAX_SUBJ_CODE_LEN];
            if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) continue;
            str_to_upper(code);
            const Subject *sub = subject_find_by_code(state, code);
            if (!sub) {
                ui_print_error("Subject Code not found.");
                pause_screen();
                continue;
            }
            printf("\nSubject: %s - %s (Planned: %d classes)\n",
                   sub->code, sub->name, sub->total_planned_classes);
            ui_print_divider('-', 88);
            printf("%-10s %-22s %6s %6s %7s %7s %6s %-11s\n",
                   "StudID", "Name", "Att", "Cond", "Pct%", "Max%", "Need", "Risk");
            ui_print_divider('-', 88);
            int count = 0;
            for (size_t i = 0; i < state->enrollment_count; ++i) {
                if (str_casecmp_local(state->enrollments[i].subject_code, sub->code) != 0) continue;
                const Student *st = student_find_by_id(state, state->enrollments[i].student_id);
                SubjectEligibility se;
                if (!st || !eligibility_calculate_subject(state, st->id, sub->code, &se)) continue;
                count++;
                printf("%-10s %-22.22s %6d %6d %6.2f%% %6.2f%% %6d %s%-11s%s\n",
                       st->id, st->name, se.attended_effective, se.conducted_effective,
                       se.current_pct, se.max_possible_pct,
                       se.is_recoverable ? se.classes_needed : -1,
                       risk_color(se.risk_level), eligibility_risk_label(se.risk_level), ui_color_reset());
            }
            if (count == 0) ui_print_info("No students enrolled in this subject.");
            pause_screen();
        } else if (choice == 3) {
            if (state->student_count == 0) {
                ui_print_info("No students registered.");
            } else {
                for (size_t i = 0; i < state->student_count; ++i) {
                    print_student_eligibility_detail(state, &state->students[i]);
                }
            }
            pause_screen();
        }
    }
}

void recovery_menu(AppState *state) {
    ui_print_header("Module 5: Attendance Recovery Calculator & Simulator");
    if (state->student_count == 0 || state->subject_count == 0) {
        ui_print_info("Students and subjects are required.");
        pause_screen();
        return;
    }

    char sid[MAX_ID_LEN], code[MAX_SUBJ_CODE_LEN];
    if (!read_nonempty_string("Enter Student ID: ", sid, sizeof(sid))) return;
    str_to_upper(sid);
    const Student *st = student_find_by_id(state, sid);
    if (!st) {
        ui_print_error("Student not found.");
        pause_screen();
        return;
    }

    if (!read_nonempty_string("Enter Subject Code: ", code, sizeof(code))) return;
    str_to_upper(code);
    const Subject *sub = subject_find_by_code(state, code);
    if (!sub) {
        ui_print_error("Subject not found.");
        pause_screen();
        return;
    }
    if (!enrollment_exists(state, st->id, sub->code)) {
        ui_print_error("Student is not enrolled in this subject.");
        pause_screen();
        return;
    }

    SubjectEligibility se;
    eligibility_calculate_subject(state, st->id, sub->code, &se);
    double thr = state->settings.min_attendance_pct;

    printf("\nRecovery Analysis for %s (%s) in %s (%s)\n", st->name, st->id, sub->name, sub->code);
    ui_print_divider('-', 68);
    printf("  Present: %d | Absent: %d | On-Duty: %d\n",
           se.present_count, se.absent_count, se.on_duty_count);
    printf("  Effective Attended / Conducted : %d / %d\n",
           se.attended_effective, se.conducted_effective);
    printf("  Planned Classes / Remaining    : %d / %d\n",
           se.planned_classes, se.remaining_classes);
    printf("  Current Attendance             : %.2f%% (Required: %.1f%%)\n",
           se.current_pct, thr);
    printf("  Max Achievable Attendance      : %.2f%%\n", se.max_possible_pct);

    if (!se.is_recoverable) {
        ui_print_error("RECOVERY NOT POSSIBLE within remaining planned classes.");
        printf("  Even attending all %d remaining classes yields %.2f%% (< %.1f%%).\n",
               se.remaining_classes, se.max_possible_pct, thr);
    } else if (se.is_eligible) {
        ui_print_success("Currently ELIGIBLE.");
        printf("  Safe Skips Allowed (theoretical): %d class(es)\n", se.safe_skips_left);
        int bounded_skips = se.safe_skips_left < se.remaining_classes
                                ? se.safe_skips_left
                                : se.remaining_classes;
        printf("  Safe Skips Within Remaining    : %d class(es)\n", bounded_skips);
    } else {
        ui_print_warning("Currently BELOW threshold, but RECOVERABLE.");
        printf("  Consecutive Classes Needed     : %d out of %d remaining\n",
               se.classes_needed, se.remaining_classes);
    }

    printf("\nProjected Scenarios (with %d remaining classes):\n", se.remaining_classes);
    int rem = se.remaining_classes;
    int scen_att[3] = {rem, (rem * 3) / 4, rem / 2};
    const char *scen_names[3] = {
        "Best Case (Attend 100% of remaining)",
        "Moderate  (Attend ~75% of remaining)",
        "Half      (Attend  50% of remaining)"
    };
    for (int i = 0; i < 3; ++i) {
        int proj_att = se.attended_effective + scen_att[i];
        int proj_cond = se.conducted_effective + rem;
        double proj_pct = proj_cond > 0 ? 100.0 * (double)proj_att / (double)proj_cond : 0.0;
        printf("  %-38s -> %6.2f%% [%s]\n",
               scen_names[i], proj_pct,
               (proj_pct + 1e-9 >= thr) ? "ELIGIBLE" : "INELIGIBLE");
    }

    if (read_confirm("\nRun custom attendance simulation?")) {
        int fut_att = 0, fut_miss = 0;
        if (read_int_range("Future classes to ATTEND (0-300): ", 0, 300, &fut_att) &&
            read_int_range("Future classes to MISS   (0-300): ", 0, 300, &fut_miss)) {
            int new_att = se.attended_effective + fut_att;
            int new_cond = se.conducted_effective + fut_att + fut_miss;
            if (new_cond == 0) {
                ui_print_warning("Total classes would be 0; cannot compute percentage.");
            } else {
                double proj = 100.0 * (double)new_att / (double)new_cond;
                printf("\nSimulated Result: %d / %d = %.2f%% -> %s\n",
                       new_att, new_cond, proj,
                       (proj + 1e-9 >= thr) ? "ELIGIBLE" : "BELOW THRESHOLD");
            }
        }
    }
    pause_screen();
}

void risk_menu(AppState *state) {
    ui_print_header("Module 6: Attendance Risk Analyzer");
    double thr = state->settings.min_attendance_pct;
    double safe_thr = thr + state->settings.safe_margin_pct;
    double warn_thr = thr - state->settings.warning_below_margin_pct;

    printf("Risk Criteria:\n");
    printf("  %sSAFE%s       : >= %.1f%%\n", ui_color_green(), ui_color_reset(), safe_thr);
    printf("  %sWARNING%s    : %.1f%% to %.1f%% (and recoverable)\n",
           ui_color_yellow(), ui_color_reset(), warn_thr, safe_thr - 0.01);
    printf("  %sCRITICAL%s   : < %.1f%% (but still recoverable)\n",
           ui_color_red(), ui_color_reset(), warn_thr);
    printf("  %sINELIGIBLE%s : Cannot reach %.1f%% even attending all remaining classes\n\n",
           ui_color_red(), ui_color_reset(), thr);

    if (state->enrollment_count == 0) {
        ui_print_info("No enrollments recorded.");
        pause_screen();
        return;
    }

    printf("Filter: [0] All  [1] SAFE  [2] WARNING  [3] CRITICAL  [4] INELIGIBLE\n");
    int filter = 0;
    if (!read_int_range("Select filter: ", 0, 4, &filter)) return;

    int counts[4] = {0, 0, 0, 0};
    ui_print_divider('-', 90);
    printf("%-10s %-20s %-8s %6s %6s %7s %7s %-11s\n",
           "StudID", "Student Name", "Subj", "Att", "Cond", "Pct%", "Max%", "Risk");
    ui_print_divider('-', 90);

    for (size_t i = 0; i < state->enrollment_count; ++i) {
        const Enrollment *e = &state->enrollments[i];
        const Student *st = student_find_by_id(state, e->student_id);
        SubjectEligibility se;
        if (!st || !eligibility_calculate_subject(state, e->student_id, e->subject_code, &se)) {
            continue;
        }
        counts[se.risk_level]++;

        if (filter != 0 && (int)se.risk_level != (filter - 1)) continue;

        printf("%-10s %-20.20s %-8s %6d %6d %6.2f%% %6.2f%% %s%-11s%s\n",
               st->id, st->name, se.subject_code,
               se.attended_effective, se.conducted_effective,
               se.current_pct, se.max_possible_pct,
               risk_color(se.risk_level), eligibility_risk_label(se.risk_level), ui_color_reset());
    }

    printf("\nSummary across %zu enrollments: SAFE=%d | WARNING=%d | CRITICAL=%d | INELIGIBLE=%d\n",
           state->enrollment_count, counts[0], counts[1], counts[2], counts[3]);
    pause_screen();
}

#ifndef ELIGIBILITY_H
#define ELIGIBILITY_H

#include "common.h"

typedef struct {
    char student_id[MAX_ID_LEN];
    char subject_code[MAX_SUBJ_CODE_LEN];
    int present_count;
    int absent_count;
    int on_duty_count;
    int attended_effective;
    int conducted_effective;
    int total_records;
    int planned_classes;
    int remaining_classes;
    double current_pct;
    double max_possible_pct;
    int classes_needed;
    int safe_skips_left;
    int has_data;
    int is_eligible;
    int is_recoverable;
    RiskLevel risk_level;
    char explanation[256];
} SubjectEligibility;

int eligibility_calculate_subject(const AppState *state, const char *student_id,
                                  const char *subject_code, SubjectEligibility *out);

int eligibility_calculate_student_overall(const AppState *state, const char *student_id,
                                          int *out_attended, int *out_conducted,
                                          int *out_remaining, double *out_pct,
                                          RiskLevel *out_risk);

const char *eligibility_risk_label(RiskLevel level);
const char *eligibility_od_policy_label(OnDutyPolicy policy);

int eligibility_calc_classes_needed(int attended, int conducted, double threshold_pct);
int eligibility_calc_safe_skips(int attended, int conducted, double threshold_pct);

void eligibility_menu(AppState *state);
void recovery_menu(AppState *state);
void risk_menu(AppState *state);

#endif /* ELIGIBILITY_H */

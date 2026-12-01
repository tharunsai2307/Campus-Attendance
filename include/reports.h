#ifndef REPORTS_H
#define REPORTS_H

#include "common.h"

void reports_menu(AppState *state);

void report_individual_student(const AppState *state, int export_csv);
void report_subject_wise(const AppState *state, int export_csv);
void report_department(const AppState *state, int export_csv);
void report_eligibility(const AppState *state, int export_csv);
void report_risk(const AppState *state, int export_csv);
void report_recovery(const AppState *state, int export_csv);
void report_class_summary(const AppState *state, int export_csv);

#endif /* REPORTS_H */

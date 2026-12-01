#ifndef ANALYTICS_H
#define ANALYTICS_H

#include "common.h"

void analytics_menu(AppState *state);

void analytics_show_overview(const AppState *state);
void analytics_show_subject_comparison(const AppState *state);
void analytics_show_department_stats(const AppState *state);
void analytics_show_distribution(const AppState *state);

#endif /* ANALYTICS_H */

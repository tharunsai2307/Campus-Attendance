#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>

/* Terminal color and UI helpers */
void ui_init(int use_colors);
void ui_set_colors_enabled(int enabled);
int ui_colors_enabled(void);

void ui_print_banner(const char *title, const char *subtitle);
void ui_print_header(const char *title);
void ui_print_divider(char ch, int width);
void ui_print_success(const char *msg);
void ui_print_warning(const char *msg);
void ui_print_error(const char *msg);
void ui_print_info(const char *msg);

const char *ui_color_green(void);
const char *ui_color_yellow(void);
const char *ui_color_red(void);
const char *ui_color_cyan(void);
const char *ui_color_bold(void);
const char *ui_color_reset(void);

/* Safe input helpers */
int read_line(char *buf, size_t size);
int read_nonempty_string(const char *prompt, char *buf, size_t size);
int read_optional_string(const char *prompt, char *buf, size_t size);
int read_int_range(const char *prompt, int min_val, int max_val, int *out);
int read_double_range(const char *prompt, double min_val, double max_val, double *out);
int read_confirm(const char *prompt);
int read_date_input(const char *prompt, char *buf, size_t size, int allow_today_default);
void pause_screen(void);

/* String helpers */
void str_trim(char *str);
void str_to_upper(char *str);
int str_casecmp_local(const char *a, const char *b);
int str_contains_ci(const char *haystack, const char *needle);
int is_valid_email_basic(const char *email);

/* Date helpers */
int is_valid_date(const char *date);
void get_current_date(char *buf, size_t size);
void get_current_timestamp(char *buf, size_t size);

/* Filesystem helper */
int ensure_directory(const char *path);

#endif /* UTILS_H */

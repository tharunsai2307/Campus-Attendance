#include "utils.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

static int g_colors_enabled = 0;

void ui_init(int use_colors) {
    if (!use_colors) {
        g_colors_enabled = 0;
        return;
    }
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD dwMode = 0;
        if (GetConsoleMode(hOut, &dwMode)) {
            dwMode |= 0x0004; /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */
            if (SetConsoleMode(hOut, dwMode)) {
                g_colors_enabled = 1;
                return;
            }
        }
    }
    g_colors_enabled = 0;
#else
    g_colors_enabled = 1;
#endif
}

void ui_set_colors_enabled(int enabled) {
    ui_init(enabled);
}

int ui_colors_enabled(void) {
    return g_colors_enabled;
}

const char *ui_color_green(void)  { return g_colors_enabled ? "\x1b[32m" : ""; }
const char *ui_color_yellow(void) { return g_colors_enabled ? "\x1b[33m" : ""; }
const char *ui_color_red(void)    { return g_colors_enabled ? "\x1b[31m" : ""; }
const char *ui_color_cyan(void)   { return g_colors_enabled ? "\x1b[36m" : ""; }
const char *ui_color_bold(void)   { return g_colors_enabled ? "\x1b[1m"  : ""; }
const char *ui_color_reset(void)  { return g_colors_enabled ? "\x1b[0m"  : ""; }

void ui_print_divider(char ch, int width) {
    for (int i = 0; i < width; ++i) {
        putchar(ch);
    }
    putchar('\n');
}

void ui_print_banner(const char *title, const char *subtitle) {
    printf("\n%s%s", ui_color_cyan(), ui_color_bold());
    ui_print_divider('=', 74);
    printf("  %s\n", title);
    if (subtitle && subtitle[0] != '\0') {
        printf("  %s\n", subtitle);
    }
    ui_print_divider('=', 74);
    printf("%s", ui_color_reset());
}

void ui_print_header(const char *title) {
    printf("\n%s%s--- %s ---%s\n", ui_color_cyan(), ui_color_bold(), title, ui_color_reset());
}

void ui_print_success(const char *msg) {
    printf("%s[OK] %s%s\n", ui_color_green(), msg, ui_color_reset());
}

void ui_print_warning(const char *msg) {
    printf("%s[WARN] %s%s\n", ui_color_yellow(), msg, ui_color_reset());
}

void ui_print_error(const char *msg) {
    printf("%s[ERROR] %s%s\n", ui_color_red(), msg, ui_color_reset());
}

void ui_print_info(const char *msg) {
    printf("%s[INFO] %s%s\n", ui_color_cyan(), msg, ui_color_reset());
}

void str_trim(char *str) {
    if (!str) return;
    size_t len = strlen(str);
    while (len > 0 && isspace((unsigned char)str[len - 1])) {
        str[--len] = '\0';
    }
    size_t start = 0;
    while (str[start] != '\0' && isspace((unsigned char)str[start])) {
        start++;
    }
    if (start > 0) {
        memmove(str, str + start, len - start + 1);
    }
}

void str_to_upper(char *str) {
    if (!str) return;
    for (; *str; ++str) {
        *str = (char)toupper((unsigned char)*str);
    }
}

int str_casecmp_local(const char *a, const char *b) {
    if (!a || !b) return (a == b) ? 0 : (a ? 1 : -1);
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int str_contains_ci(const char *haystack, const char *needle) {
    if (!haystack || !needle) return 0;
    if (*needle == '\0') return 1;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p != '\0'; ++p) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return 1;
    }
    return 0;
}

int is_valid_email_basic(const char *email) {
    if (!email || email[0] == '\0') return 0;
    const char *at = strchr(email, '@');
    if (!at || at == email) return 0;
    const char *dot = strchr(at + 1, '.');
    if (!dot || dot == at + 1 || dot[1] == '\0') return 0;
    if (strchr(email, ' ') != NULL) return 0;
    return 1;
}

int read_line(char *buf, size_t size) {
    if (!buf || size == 0) return 0;
    if (fgets(buf, (int)size, stdin) == NULL) {
        buf[0] = '\0';
        return 0;
    }
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        int ch;
        while ((ch = getchar()) != '\n' && ch != EOF) {
            /* flush remainder of line */
        }
    }
    str_trim(buf);
    return 1;
}

int read_nonempty_string(const char *prompt, char *buf, size_t size) {
    while (1) {
        printf("%s", prompt);
        if (!read_line(buf, size)) return 0;
        if (buf[0] != '\0') return 1;
        ui_print_error("Input cannot be empty. Please try again.");
    }
}

int read_optional_string(const char *prompt, char *buf, size_t size) {
    printf("%s", prompt);
    return read_line(buf, size);
}

int read_int_range(const char *prompt, int min_val, int max_val, int *out) {
    char buf[64];
    while (1) {
        printf("%s", prompt);
        if (!read_line(buf, sizeof(buf))) return 0;
        if (buf[0] == '\0') {
            ui_print_error("Please enter a valid integer.");
            continue;
        }
        char *endptr = NULL;
        errno = 0;
        long val = strtol(buf, &endptr, 10);
        if (errno != 0 || endptr == buf || *endptr != '\0') {
            ui_print_error("Invalid number format. Please enter digits only.");
            continue;
        }
        if (val < min_val || val > max_val) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Value must be between %d and %d.", min_val, max_val);
            ui_print_error(msg);
            continue;
        }
        *out = (int)val;
        return 1;
    }
}

int read_double_range(const char *prompt, double min_val, double max_val, double *out) {
    char buf[64];
    while (1) {
        printf("%s", prompt);
        if (!read_line(buf, sizeof(buf))) return 0;
        if (buf[0] == '\0') {
            ui_print_error("Please enter a valid number.");
            continue;
        }
        char *endptr = NULL;
        errno = 0;
        double val = strtod(buf, &endptr);
        if (errno != 0 || endptr == buf || *endptr != '\0') {
            ui_print_error("Invalid decimal number format.");
            continue;
        }
        if (val < min_val || val > max_val) {
            char msg[128];
            snprintf(msg, sizeof(msg), "Value must be between %.2f and %.2f.", min_val, max_val);
            ui_print_error(msg);
            continue;
        }
        *out = val;
        return 1;
    }
}

int read_confirm(const char *prompt) {
    char buf[16];
    while (1) {
        printf("%s (y/n): ", prompt);
        if (!read_line(buf, sizeof(buf))) return 0;
        if (str_casecmp_local(buf, "y") == 0 || str_casecmp_local(buf, "yes") == 0) return 1;
        if (str_casecmp_local(buf, "n") == 0 || str_casecmp_local(buf, "no") == 0) return 0;
        ui_print_error("Please enter 'y' or 'n'.");
    }
}

static int is_leap_year(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int is_valid_date(const char *date) {
    if (!date || strlen(date) != 10) return 0;
    if (date[4] != '-' || date[7] != '-') return 0;
    for (int i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (!isdigit((unsigned char)date[i])) return 0;
    }
    int year = atoi(date);
    int month = atoi(date + 5);
    int day = atoi(date + 8);
    if (year < 1900 || year > 2100) return 0;
    if (month < 1 || month > 12) return 0;
    int days_in_month[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && is_leap_year(year)) days_in_month[2] = 29;
    if (day < 1 || day > days_in_month[month]) return 0;
    return 1;
}

void get_current_date(char *buf, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info) {
        strftime(buf, size, "%Y-%m-%d", tm_info);
    } else if (size > 0) {
        snprintf(buf, size, "2026-01-01");
    }
}

void get_current_timestamp(char *buf, size_t size) {
    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    if (tm_info) {
        strftime(buf, size, "%Y%m%d_%H%M%S", tm_info);
    } else if (size > 0) {
        snprintf(buf, size, "backup");
    }
}

int read_date_input(const char *prompt, char *buf, size_t size, int allow_today_default) {
    char today[16];
    get_current_date(today, sizeof(today));
    while (1) {
        if (allow_today_default) {
            printf("%s [YYYY-MM-DD, Enter for %s]: ", prompt, today);
        } else {
            printf("%s [YYYY-MM-DD]: ", prompt);
        }
        if (!read_line(buf, size)) return 0;
        if (allow_today_default && buf[0] == '\0') {
            snprintf(buf, size, "%s", today);
            return 1;
        }
        if (is_valid_date(buf)) return 1;
        ui_print_error("Invalid date. Use YYYY-MM-DD format (e.g., 2026-12-01).");
    }
}

void pause_screen(void) {
    char buf[8];
    printf("\nPress Enter to continue...");
    read_line(buf, sizeof(buf));
}

int ensure_directory(const char *path) {
    if (!path || path[0] == '\0') return 0;
#ifdef _WIN32
    if (_mkdir(path) == 0 || errno == EEXIST) return 1;
#else
    if (mkdir(path, 0755) == 0 || errno == EEXIST) return 1;
#endif
    return 0;
}

#include "attendance.h"
#include "common.h"
#include "eligibility.h"
#include "json_util.h"
#include "od_request.h"
#include "storage.h"
#include "student.h"
#include "subject.h"
#include "utils.h"

#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define CLOSESOCK closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int socket_t;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define CLOSESOCK close
#endif

#define SERVER_PORT 8080
#define MAX_REQ_BUF 65536
#define MAX_SESSIONS 128

typedef struct {
    int active;
    char token[48];
    char username[MAX_ID_LEN];
    char full_name[MAX_NAME_LEN];
    UserRole role;
    char student_id[MAX_ID_LEN];
} AuthSession;

static AppState g_state;
static AuthSession g_sessions[MAX_SESSIONS];

static void hash_password(const char *username, const char *password, char *out, size_t out_size) {
    uint64_t h1 = 14695981039346656037ULL;
    uint64_t h2 = 0x9e3779b97f4a7c15ULL;
    const char *salt = "CAMPUS_ATT_2026";
    for (const char *p = salt; *p; ++p) {
        h1 ^= (unsigned char)*p;
        h1 *= 1099511628211ULL;
    }
    for (const char *p = username; *p; ++p) {
        h1 ^= (unsigned char)tolower((unsigned char)*p);
        h1 *= 1099511628211ULL;
    }
    for (const char *p = password; *p; ++p) {
        h1 ^= (unsigned char)*p;
        h1 *= 1099511628211ULL;
        h2 = (h2 * 33ULL) ^ (unsigned char)*p;
    }
    snprintf(out, out_size, "%016llx%016llx",
             (unsigned long long)h1, (unsigned long long)h2);
}

static int find_user_index(const char *username) {
    for (size_t i = 0; i < g_state.user_count; ++i) {
        if (str_casecmp_local(g_state.users[i].username, username) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static int add_user_account(const char *username, const char *full_name,
                            const char *password, UserRole role, const char *student_id) {
    if (find_user_index(username) >= 0) return 0;
    if (g_state.user_count == g_state.user_cap) {
        size_t new_cap = g_state.user_cap == 0 ? 16 : g_state.user_cap * 2;
        UserAccount *p = realloc(g_state.users, new_cap * sizeof(UserAccount));
        if (!p) return -1;
        g_state.users = p;
        g_state.user_cap = new_cap;
    }
    UserAccount *u = &g_state.users[g_state.user_count++];
    memset(u, 0, sizeof(*u));
    snprintf(u->username, sizeof(u->username), "%s", username);
    snprintf(u->full_name, sizeof(u->full_name), "%s", full_name);
    hash_password(username, password, u->password_hash, sizeof(u->password_hash));
    u->role = role;
    if (student_id) snprintf(u->student_id, sizeof(u->student_id), "%s", student_id);
    return storage_save_users(&g_state) ? 1 : -1;
}

static void ensure_default_admin(void) {
    if (g_state.user_count == 0) {
        add_user_account("admin", "Campus Administrator", "admin123", ROLE_ADMIN, "");
    }
}

static const AuthSession *create_session(const UserAccount *u) {
    static unsigned long seq = 1;
    int slot = 0;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (!g_sessions[i].active) {
            slot = i;
            break;
        }
    }
    AuthSession *s = &g_sessions[slot];
    memset(s, 0, sizeof(*s));
    s->active = 1;
    snprintf(s->token, sizeof(s->token), "tok_%lx_%lx_%x",
             (unsigned long)time(NULL), seq++, rand() & 0xffff);
    snprintf(s->username, sizeof(s->username), "%s", u->username);
    snprintf(s->full_name, sizeof(s->full_name), "%s", u->full_name);
    s->role = u->role;
    snprintf(s->student_id, sizeof(s->student_id), "%s", u->student_id);
    return s;
}

static const AuthSession *find_session(const char *token) {
    if (!token || token[0] == '\0') return NULL;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (g_sessions[i].active && strcmp(g_sessions[i].token, token) == 0) {
            return &g_sessions[i];
        }
    }
    return NULL;
}

static void invalidate_session(const char *token) {
    if (!token) return;
    for (int i = 0; i < MAX_SESSIONS; ++i) {
        if (g_sessions[i].active && strcmp(g_sessions[i].token, token) == 0) {
            g_sessions[i].active = 0;
        }
    }
}

static void send_response(socket_t client, int status_code, const char *status_text,
                          const char *content_type, const char *body, size_t body_len) {
    char header[1024];
    int hlen = snprintf(
        header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type, Authorization\r\n"
        "Connection: close\r\n"
        "\r\n",
        status_code, status_text, content_type, body_len);

    if (hlen > 0) {
        send(client, header, hlen, 0);
    }
    if (body && body_len > 0) {
        size_t sent = 0;
        while (sent < body_len) {
            int n = send(client, body + sent, (int)(body_len - sent), 0);
            if (n <= 0) break;
            sent += (size_t)n;
        }
    }
}

static void send_json(socket_t client, int status_code, const char *status_text, const char *json) {
    send_response(client, status_code, status_text, "application/json; charset=utf-8",
                  json, json ? strlen(json) : 0);
}

static void send_error_json(socket_t client, int status_code, const char *status_text, const char *msg) {
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "{\"error\":");
    jbuf_append_str(&jb, msg);
    jbuf_append(&jb, "}");
    send_json(client, status_code, status_text, jb.data);
    jbuf_free(&jb);
}

static void url_decode(const char *src, char *dst, size_t dst_size) {
    size_t i = 0;
    while (*src && i + 1 < dst_size) {
        if (*src == '%' && isxdigit((unsigned char)src[1]) && isxdigit((unsigned char)src[2])) {
            char hex[3] = {src[1], src[2], '\0'};
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = '\0';
}

static int get_query_param(const char *query, const char *key, char *out, size_t out_size) {
    if (!query || !key || !out || out_size == 0) return 0;
    out[0] = '\0';
    size_t klen = strlen(key);
    const char *p = query;
    while (*p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char *val = p + klen + 1;
            const char *amp = strchr(val, '&');
            size_t vlen = amp ? (size_t)(amp - val) : strlen(val);
            char raw[256];
            if (vlen >= sizeof(raw)) vlen = sizeof(raw) - 1;
            memcpy(raw, val, vlen);
            raw[vlen] = '\0';
            url_decode(raw, out, out_size);
            return 1;
        }
        const char *next = strchr(p, '&');
        if (!next) break;
        p = next + 1;
    }
    return 0;
}

static void append_settings_json(JsonBuf *jb, const SystemSettings *s) {
    jbuf_appendf(jb,
        "{\"minAttendancePct\":%.2f,\"safeMarginPct\":%.2f,"
        "\"warningBelowMarginPct\":%.2f,\"odPolicy\":%d,"
        "\"odPolicyLabel\":",
        s->min_attendance_pct, s->safe_margin_pct,
        s->warning_below_margin_pct, (int)s->od_policy);
    jbuf_append_str(jb, eligibility_od_policy_label(s->od_policy));
    jbuf_appendf(jb, ",\"defaultPlannedClasses\":%d,\"useColors\":%s}",
                 s->default_planned_classes, s->use_colors ? "true" : "false");
}

static void handle_get_health(socket_t client) {
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_appendf(&jb,
        "{\"status\":\"ok\",\"app\":\"%s\",\"version\":\"%s\","
        "\"students\":%zu,\"subjects\":%zu,\"enrollments\":%zu,\"attendance\":%zu}",
        APP_NAME, APP_VERSION,
        g_state.student_count, g_state.subject_count,
        g_state.enrollment_count, g_state.attendance_count);
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_get_analytics_payload(socket_t client) {
    JsonBuf jb;
    jbuf_init(&jb);

    int eligible_students = 0, students_with_data = 0;
    int risk_overall[4] = {0, 0, 0, 0};
    int risk_enrollments[4] = {0, 0, 0, 0};
    int buckets[5] = {0, 0, 0, 0, 0};
    double sum_pct = 0.0;
    const Student *best_st = NULL, *worst_st = NULL;
    double best_pct = -1.0, worst_pct = 101.0;

    for (size_t i = 0; i < g_state.student_count; ++i) {
        const Student *st = &g_state.students[i];
        int att = 0, cond = 0, rem = 0;
        double pct = 0.0;
        RiskLevel r = RISK_SAFE;
        if (eligibility_calculate_student_overall(&g_state, st->id, &att, &cond, &rem, &pct, &r)) {
            students_with_data++;
            sum_pct += pct;
            if (pct + 1e-9 >= g_state.settings.min_attendance_pct) eligible_students++;
            risk_overall[r]++;
            if (pct >= 85.0) buckets[4]++;
            else if (pct >= 75.0) buckets[3]++;
            else if (pct >= 65.0) buckets[2]++;
            else if (pct >= 50.0) buckets[1]++;
            else buckets[0]++;
            if (pct > best_pct) { best_pct = pct; best_st = st; }
            if (pct < worst_pct) { worst_pct = pct; worst_st = st; }
        }
    }

    for (size_t i = 0; i < g_state.enrollment_count; ++i) {
        SubjectEligibility se;
        if (eligibility_calculate_subject(&g_state, g_state.enrollments[i].student_id,
                                          g_state.enrollments[i].subject_code, &se)) {
            risk_enrollments[se.risk_level]++;
        }
    }

    double avg_pct = students_with_data > 0 ? (sum_pct / students_with_data) : 0.0;

    jbuf_append(&jb, "{\"overview\":{");
    jbuf_appendf(&jb,
        "\"totalStudents\":%zu,\"totalSubjects\":%zu,"
        "\"totalEnrollments\":%zu,\"totalAttendanceRecords\":%zu,"
        "\"studentsWithData\":%d,\"eligibleStudents\":%d,"
        "\"campusAveragePct\":%.2f,"
        "\"overallRisk\":{\"safe\":%d,\"warning\":%d,\"critical\":%d,\"ineligible\":%d},"
        "\"enrollmentRisk\":{\"safe\":%d,\"warning\":%d,\"critical\":%d,\"ineligible\":%d}",
        g_state.student_count, g_state.subject_count,
        g_state.enrollment_count, g_state.attendance_count,
        students_with_data, eligible_students, avg_pct,
        risk_overall[0], risk_overall[1], risk_overall[2], risk_overall[3],
        risk_enrollments[0], risk_enrollments[1], risk_enrollments[2], risk_enrollments[3]);

    if (best_st) {
        jbuf_append(&jb, ",\"highestStudent\":{\"id\":");
        jbuf_append_str(&jb, best_st->id);
        jbuf_append(&jb, ",\"name\":");
        jbuf_append_str(&jb, best_st->name);
        jbuf_appendf(&jb, ",\"pct\":%.2f}", best_pct);
    } else {
        jbuf_append(&jb, ",\"highestStudent\":null");
    }
    if (worst_st) {
        jbuf_append(&jb, ",\"lowestStudent\":{\"id\":");
        jbuf_append_str(&jb, worst_st->id);
        jbuf_append(&jb, ",\"name\":");
        jbuf_append_str(&jb, worst_st->name);
        jbuf_appendf(&jb, ",\"pct\":%.2f}", worst_pct);
    } else {
        jbuf_append(&jb, ",\"lowestStudent\":null");
    }
    jbuf_append(&jb, "},");

    /* Subject comparison */
    jbuf_append(&jb, "\"subjectComparison\":[");
    for (size_t i = 0; i < g_state.subject_count; ++i) {
        const Subject *sub = &g_state.subjects[i];
        int enrolled = 0, with_data = 0, elig = 0, at_risk = 0;
        double s_sum = 0.0;
        for (size_t j = 0; j < g_state.enrollment_count; ++j) {
            if (str_casecmp_local(g_state.enrollments[j].subject_code, sub->code) != 0) continue;
            enrolled++;
            SubjectEligibility se;
            if (eligibility_calculate_subject(&g_state, g_state.enrollments[j].student_id,
                                              sub->code, &se) && se.has_data) {
                with_data++;
                s_sum += se.current_pct;
                if (se.is_eligible) elig++;
                if (se.risk_level != RISK_SAFE) at_risk++;
            }
        }
        if (i > 0) jbuf_append(&jb, ",");
        jbuf_append(&jb, "{\"code\":");
        jbuf_append_str(&jb, sub->code);
        jbuf_append(&jb, ",\"name\":");
        jbuf_append_str(&jb, sub->name);
        jbuf_append(&jb, ",\"faculty\":");
        jbuf_append_str(&jb, sub->faculty);
        jbuf_appendf(&jb, ",\"semester\":%d,\"enrolled\":%d,\"avgPct\":%.2f,\"eligible\":%d,\"atRisk\":%d}",
                     sub->semester, enrolled, with_data > 0 ? (s_sum / with_data) : 0.0, elig, at_risk);
    }
    jbuf_append(&jb, "],");

    /* Department stats */
    char depts[64][MAX_DEPT_LEN];
    int dept_count = 0;
    for (size_t i = 0; i < g_state.student_count; ++i) {
        int found = 0;
        for (int d = 0; d < dept_count; ++d) {
            if (str_casecmp_local(depts[d], g_state.students[i].department) == 0) {
                found = 1;
                break;
            }
        }
        if (!found && dept_count < 64) {
            snprintf(depts[dept_count++], MAX_DEPT_LEN, "%s", g_state.students[i].department);
        }
    }
    jbuf_append(&jb, "\"departmentStats\":[");
    for (int d = 0; d < dept_count; ++d) {
        int st_cnt = 0, with_data = 0, elig = 0;
        double d_sum = 0.0;
        for (size_t i = 0; i < g_state.student_count; ++i) {
            if (str_casecmp_local(g_state.students[i].department, depts[d]) != 0) continue;
            st_cnt++;
            int att = 0, cond = 0, rem = 0;
            double pct = 0.0;
            RiskLevel r = RISK_SAFE;
            if (eligibility_calculate_student_overall(&g_state, g_state.students[i].id,
                                                      &att, &cond, &rem, &pct, &r)) {
                with_data++;
                d_sum += pct;
                if (pct + 1e-9 >= g_state.settings.min_attendance_pct) elig++;
            }
        }
        if (d > 0) jbuf_append(&jb, ",");
        jbuf_append(&jb, "{\"department\":");
        jbuf_append_str(&jb, depts[d]);
        jbuf_appendf(&jb, ",\"students\":%d,\"avgPct\":%.2f,\"eligible\":%d}",
                     st_cnt, with_data > 0 ? (d_sum / with_data) : 0.0, elig);
    }
    jbuf_append(&jb, "],");

    /* Distribution */
    jbuf_appendf(&jb,
        "\"distribution\":["
        "{\"range\":\"<50%%\",\"count\":%d},"
        "{\"range\":\"50-64%%\",\"count\":%d},"
        "{\"range\":\"65-74%%\",\"count\":%d},"
        "{\"range\":\"75-84%%\",\"count\":%d},"
        "{\"range\":\"85-100%%\",\"count\":%d}"
        "],\"settings\":",
        buckets[0], buckets[1], buckets[2], buckets[3], buckets[4]);
    append_settings_json(&jb, &g_state.settings);
    jbuf_append(&jb, "}");

    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_login(socket_t client, const char *body) {
    char username[MAX_ID_LEN], password[64];
    if (!json_get_string(body, "username", username, sizeof(username)) || username[0] == '\0' ||
        !json_get_string(body, "password", password, sizeof(password)) || password[0] == '\0') {
        send_error_json(client, 400, "Bad Request", "Username and password are required.");
        return;
    }
    str_trim(username);

    int idx = find_user_index(username);
    if (idx < 0) {
        send_error_json(client, 401, "Unauthorized", "Invalid username or password.");
        return;
    }
    UserAccount *u = &g_state.users[idx];
    char hash[64];
    hash_password(u->username, password, hash, sizeof(hash));
    if (strcmp(hash, u->password_hash) != 0) {
        send_error_json(client, 401, "Unauthorized", "Invalid username or password.");
        return;
    }

    const AuthSession *sess = create_session(u);
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "{\"token\":"); jbuf_append_str(&jb, sess->token);
    jbuf_append(&jb, ",\"username\":"); jbuf_append_str(&jb, sess->username);
    jbuf_append(&jb, ",\"fullName\":"); jbuf_append_str(&jb, sess->full_name);
    jbuf_append(&jb, ",\"role\":"); jbuf_append_str(&jb, sess->role == ROLE_ADMIN ? "ADMIN" : "STUDENT");
    jbuf_append(&jb, ",\"studentId\":"); jbuf_append_str(&jb, sess->student_id);
    jbuf_append(&jb, "}");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_register(socket_t client, const char *body) {
    char username[MAX_ID_LEN], full_name[MAX_NAME_LEN], password[64], role_str[16], student_id[MAX_ID_LEN];
    if (!json_get_string(body, "username", username, sizeof(username)) || username[0] == '\0' ||
        !json_get_string(body, "password", password, sizeof(password)) || strlen(password) < 4 ||
        !json_get_string(body, "role", role_str, sizeof(role_str))) {
        send_error_json(client, 400, "Bad Request", "Username, password (min 4 chars), and role are required.");
        return;
    }
    str_trim(username);
    json_get_string(body, "fullName", full_name, sizeof(full_name));
    str_trim(full_name);

    UserRole role = (str_casecmp_local(role_str, "STUDENT") == 0) ? ROLE_STUDENT : ROLE_ADMIN;
    student_id[0] = '\0';

    if (role == ROLE_STUDENT) {
        if (!json_get_string(body, "studentId", student_id, sizeof(student_id)) || student_id[0] == '\0') {
            snprintf(student_id, sizeof(student_id), "%s", username);
        }
        str_trim(student_id);
        str_to_upper(student_id);
        str_to_upper(username);

        const Student *st = student_find_by_id(&g_state, student_id);
        if (!st) {
            send_error_json(client, 404, "Not Found",
                            "Student ID not found. Ask an Administrator to register your student profile first.");
            return;
        }
        if (full_name[0] == '\0') {
            snprintf(full_name, sizeof(full_name), "%s", st->name);
        }
    } else {
        if (full_name[0] == '\0') {
            snprintf(full_name, sizeof(full_name), "%s", username);
        }
    }

    int res = add_user_account(username, full_name, password, role, student_id);
    if (res == 0) {
        send_error_json(client, 409, "Conflict", "Username already exists.");
        return;
    }
    if (res < 0) {
        send_error_json(client, 500, "Internal Server Error", "Failed to save user account.");
        return;
    }

    int idx = find_user_index(username);
    const AuthSession *sess = create_session(&g_state.users[idx]);
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "{\"token\":"); jbuf_append_str(&jb, sess->token);
    jbuf_append(&jb, ",\"username\":"); jbuf_append_str(&jb, sess->username);
    jbuf_append(&jb, ",\"fullName\":"); jbuf_append_str(&jb, sess->full_name);
    jbuf_append(&jb, ",\"role\":"); jbuf_append_str(&jb, sess->role == ROLE_ADMIN ? "ADMIN" : "STUDENT");
    jbuf_append(&jb, ",\"studentId\":"); jbuf_append_str(&jb, sess->student_id);
    jbuf_append(&jb, "}");
    send_json(client, 201, "Created", jb.data);
    jbuf_free(&jb);
}

static void handle_post_test_login(socket_t client, const char *body) {
    char role_str[16] = "ADMIN";
    json_get_string(body, "role", role_str, sizeof(role_str));
    UserRole role = (str_casecmp_local(role_str, "STUDENT") == 0) ? ROLE_STUDENT : ROLE_ADMIN;

    int user_idx = -1;
    if (role == ROLE_ADMIN) {
        ensure_default_admin();
        for (size_t i = 0; i < g_state.user_count; ++i) {
            if (g_state.users[i].role == ROLE_ADMIN) {
                user_idx = (int)i;
                break;
            }
        }
    } else {
        for (size_t i = 0; i < g_state.user_count; ++i) {
            if (g_state.users[i].role == ROLE_STUDENT) {
                user_idx = (int)i;
                break;
            }
        }
        if (user_idx < 0) {
            const char *sid = "STU001";
            const char *sname = "Test Student";
            if (g_state.student_count > 0) {
                sid = g_state.students[0].id;
                sname = g_state.students[0].name;
            } else {
                Student st;
                memset(&st, 0, sizeof(st));
                snprintf(st.id, sizeof(st.id), "%s", sid);
                snprintf(st.name, sizeof(st.name), "%s", sname);
                snprintf(st.department, sizeof(st.department), "CSE");
                st.year = 1;
                st.semester = 1;
                snprintf(st.section, sizeof(st.section), "A");
                snprintf(st.email, sizeof(st.email), "student@campus.edu");
                student_add(&g_state, &st);
            }
            add_user_account(sid, sname, "student123", ROLE_STUDENT, sid);
            user_idx = find_user_index(sid);
        }
    }

    if (user_idx < 0) {
        send_error_json(client, 500, "Internal Server Error", "Unable to initialize test user.");
        return;
    }

    const AuthSession *sess = create_session(&g_state.users[user_idx]);
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "{\"token\":"); jbuf_append_str(&jb, sess->token);
    jbuf_append(&jb, ",\"username\":"); jbuf_append_str(&jb, sess->username);
    jbuf_append(&jb, ",\"fullName\":"); jbuf_append_str(&jb, sess->full_name);
    jbuf_append(&jb, ",\"role\":"); jbuf_append_str(&jb, sess->role == ROLE_ADMIN ? "ADMIN" : "STUDENT");
    jbuf_append(&jb, ",\"studentId\":"); jbuf_append_str(&jb, sess->student_id);
    jbuf_append(&jb, "}");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_get_students(socket_t client, const AuthSession *sess) {
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "[");
    int first = 1;
    for (size_t i = 0; i < g_state.student_count; ++i) {
        const Student *s = &g_state.students[i];
        if (sess->role == ROLE_STUDENT && str_casecmp_local(s->id, sess->student_id) != 0) {
            continue;
        }
        int att = 0, cond = 0, rem = 0;
        double pct = 0.0;
        RiskLevel risk = RISK_SAFE;
        int has_data = eligibility_calculate_student_overall(&g_state, s->id, &att, &cond, &rem, &pct, &risk);
        if (!first) jbuf_append(&jb, ",");
        first = 0;
        jbuf_append(&jb, "{\"id\":"); jbuf_append_str(&jb, s->id);
        jbuf_append(&jb, ",\"name\":"); jbuf_append_str(&jb, s->name);
        jbuf_append(&jb, ",\"department\":"); jbuf_append_str(&jb, s->department);
        jbuf_appendf(&jb, ",\"year\":%d,\"semester\":%d", s->year, s->semester);
        jbuf_append(&jb, ",\"section\":"); jbuf_append_str(&jb, s->section);
        jbuf_append(&jb, ",\"email\":"); jbuf_append_str(&jb, s->email);
        jbuf_appendf(&jb, ",\"attended\":%d,\"conducted\":%d,\"remaining\":%d,"
                     "\"overallPct\":%.2f,\"hasData\":%s,\"riskLevel\":",
                     att, cond, rem, pct, has_data ? "true" : "false");
        jbuf_append_str(&jb, eligibility_risk_label(risk));
        jbuf_append(&jb, "}");
    }
    jbuf_append(&jb, "]");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_student(socket_t client, const char *body) {
    Student s;
    memset(&s, 0, sizeof(s));
    if (!json_get_string(body, "id", s.id, sizeof(s.id)) || s.id[0] == '\0') {
        send_error_json(client, 400, "Bad Request", "Student ID is required.");
        return;
    }
    str_trim(s.id);
    str_to_upper(s.id);

    if (!json_get_string(body, "name", s.name, sizeof(s.name)) || s.name[0] == '\0' ||
        !json_get_string(body, "department", s.department, sizeof(s.department)) || s.department[0] == '\0' ||
        !json_get_int(body, "year", &s.year) || s.year < 1 || s.year > 6 ||
        !json_get_int(body, "semester", &s.semester) || s.semester < 1 || s.semester > 12 ||
        !json_get_string(body, "section", s.section, sizeof(s.section)) || s.section[0] == '\0' ||
        !json_get_string(body, "email", s.email, sizeof(s.email)) || !is_valid_email_basic(s.email)) {
        send_error_json(client, 400, "Bad Request", "Invalid or missing student fields.");
        return;
    }
    str_trim(s.name);
    str_trim(s.department); str_to_upper(s.department);
    str_trim(s.section); str_to_upper(s.section);
    str_trim(s.email);

    int res = student_add(&g_state, &s);
    if (res == 0) {
        send_error_json(client, 409, "Conflict", "A student with this ID already exists.");
        return;
    }
    if (res < 0) {
        send_error_json(client, 500, "Internal Server Error", "Failed to save student.");
        return;
    }
    send_json(client, 201, "Created", "{\"message\":\"Student registered successfully.\"}");
}

static void handle_put_student(socket_t client, const char *id, const char *body) {
    int idx = student_find_index_by_id(&g_state, id);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "Student ID not found.");
        return;
    }
    Student *s = &g_state.students[idx];
    char buf[MAX_NAME_LEN];
    int ival = 0;
    if (json_get_string(body, "name", buf, sizeof(buf)) && buf[0] != '\0') {
        str_trim(buf);
        snprintf(s->name, sizeof(s->name), "%s", buf);
    }
    char dept_buf[MAX_DEPT_LEN];
    if (json_get_string(body, "department", dept_buf, sizeof(dept_buf)) && dept_buf[0] != '\0') {
        str_trim(dept_buf); str_to_upper(dept_buf);
        snprintf(s->department, sizeof(s->department), "%s", dept_buf);
    }
    if (json_get_int(body, "year", &ival) && ival >= 1 && ival <= 6) s->year = ival;
    if (json_get_int(body, "semester", &ival) && ival >= 1 && ival <= 12) s->semester = ival;
    char sec_buf[MAX_SECTION_LEN];
    if (json_get_string(body, "section", sec_buf, sizeof(sec_buf)) && sec_buf[0] != '\0') {
        str_trim(sec_buf); str_to_upper(sec_buf);
        snprintf(s->section, sizeof(s->section), "%s", sec_buf);
    }
    if (json_get_string(body, "email", buf, sizeof(buf)) && buf[0] != '\0') {
        str_trim(buf);
        if (!is_valid_email_basic(buf)) {
            send_error_json(client, 400, "Bad Request", "Invalid email format.");
            return;
        }
        snprintf(s->email, sizeof(s->email), "%s", buf);
    }
    if (!storage_save_students(&g_state)) {
        send_error_json(client, 500, "Internal Server Error", "Failed to save student changes.");
        return;
    }
    send_json(client, 200, "OK", "{\"message\":\"Student updated successfully.\"}");
}

static void handle_delete_student(socket_t client, const char *id) {
    int idx = student_find_index_by_id(&g_state, id);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "Student ID not found.");
        return;
    }
    storage_create_backup(&g_state);

    for (size_t i = (size_t)idx; i + 1 < g_state.student_count; ++i) {
        g_state.students[i] = g_state.students[i + 1];
    }
    g_state.student_count--;

    size_t write_e = 0;
    for (size_t i = 0; i < g_state.enrollment_count; ++i) {
        if (str_casecmp_local(g_state.enrollments[i].student_id, id) != 0) {
            g_state.enrollments[write_e++] = g_state.enrollments[i];
        }
    }
    g_state.enrollment_count = write_e;

    size_t write_a = 0;
    for (size_t i = 0; i < g_state.attendance_count; ++i) {
        if (str_casecmp_local(g_state.attendance[i].student_id, id) != 0) {
            g_state.attendance[write_a++] = g_state.attendance[i];
        }
    }
    g_state.attendance_count = write_a;

    storage_save_students(&g_state);
    storage_save_enrollments(&g_state);
    storage_save_attendance(&g_state);
    send_json(client, 200, "OK", "{\"message\":\"Student and related records deleted.\"}");
}

static void handle_get_subjects(socket_t client) {
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "[");
    for (size_t i = 0; i < g_state.subject_count; ++i) {
        const Subject *s = &g_state.subjects[i];
        size_t enrolled = 0;
        for (size_t j = 0; j < g_state.enrollment_count; ++j) {
            if (str_casecmp_local(g_state.enrollments[j].subject_code, s->code) == 0) enrolled++;
        }
        if (i > 0) jbuf_append(&jb, ",");
        jbuf_append(&jb, "{\"code\":"); jbuf_append_str(&jb, s->code);
        jbuf_append(&jb, ",\"name\":"); jbuf_append_str(&jb, s->name);
        jbuf_append(&jb, ",\"faculty\":"); jbuf_append_str(&jb, s->faculty);
        jbuf_appendf(&jb, ",\"semester\":%d,\"totalPlannedClasses\":%d,\"enrolledCount\":%zu}",
                     s->semester, s->total_planned_classes, enrolled);
    }
    jbuf_append(&jb, "]");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_subject(socket_t client, const char *body) {
    Subject sub;
    memset(&sub, 0, sizeof(sub));
    if (!json_get_string(body, "code", sub.code, sizeof(sub.code)) || sub.code[0] == '\0') {
        send_error_json(client, 400, "Bad Request", "Subject code is required.");
        return;
    }
    str_trim(sub.code);
    str_to_upper(sub.code);
    if (subject_find_index_by_code(&g_state, sub.code) >= 0) {
        send_error_json(client, 409, "Conflict", "Subject code already exists.");
        return;
    }
    if (!json_get_string(body, "name", sub.name, sizeof(sub.name)) || sub.name[0] == '\0' ||
        !json_get_string(body, "faculty", sub.faculty, sizeof(sub.faculty)) || sub.faculty[0] == '\0' ||
        !json_get_int(body, "semester", &sub.semester) || sub.semester < 1 || sub.semester > 12) {
        send_error_json(client, 400, "Bad Request", "Invalid or missing subject fields.");
        return;
    }
    if (!json_get_int(body, "totalPlannedClasses", &sub.total_planned_classes) ||
        sub.total_planned_classes < 1 || sub.total_planned_classes > 300) {
        sub.total_planned_classes = g_state.settings.default_planned_classes;
    }

    if (g_state.subject_count == g_state.subject_cap) {
        size_t new_cap = g_state.subject_cap == 0 ? 8 : g_state.subject_cap * 2;
        Subject *p = realloc(g_state.subjects, new_cap * sizeof(Subject));
        if (!p) {
            send_error_json(client, 500, "Internal Server Error", "Memory allocation failed.");
            return;
        }
        g_state.subjects = p;
        g_state.subject_cap = new_cap;
    }
    g_state.subjects[g_state.subject_count++] = sub;
    storage_save_subjects(&g_state);
    send_json(client, 201, "Created", "{\"message\":\"Subject created successfully.\"}");
}

static void handle_put_subject(socket_t client, const char *code, const char *body) {
    int idx = subject_find_index_by_code(&g_state, code);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "Subject not found.");
        return;
    }
    Subject *sub = &g_state.subjects[idx];
    char buf[MAX_SUBJ_NAME_LEN];
    int ival = 0;
    if (json_get_string(body, "name", buf, sizeof(buf)) && buf[0] != '\0') {
        str_trim(buf);
        snprintf(sub->name, sizeof(sub->name), "%s", buf);
    }
    if (json_get_string(body, "faculty", buf, sizeof(buf)) && buf[0] != '\0') {
        str_trim(buf);
        snprintf(sub->faculty, sizeof(sub->faculty), "%s", buf);
    }
    if (json_get_int(body, "semester", &ival) && ival >= 1 && ival <= 12) sub->semester = ival;
    if (json_get_int(body, "totalPlannedClasses", &ival) && ival >= 1 && ival <= 300) {
        sub->total_planned_classes = ival;
    }
    storage_save_subjects(&g_state);
    send_json(client, 200, "OK", "{\"message\":\"Subject updated successfully.\"}");
}

static void handle_delete_subject(socket_t client, const char *code) {
    int idx = subject_find_index_by_code(&g_state, code);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "Subject not found.");
        return;
    }
    storage_create_backup(&g_state);

    for (size_t i = (size_t)idx; i + 1 < g_state.subject_count; ++i) {
        g_state.subjects[i] = g_state.subjects[i + 1];
    }
    g_state.subject_count--;

    size_t write_e = 0;
    for (size_t i = 0; i < g_state.enrollment_count; ++i) {
        if (str_casecmp_local(g_state.enrollments[i].subject_code, code) != 0) {
            g_state.enrollments[write_e++] = g_state.enrollments[i];
        }
    }
    g_state.enrollment_count = write_e;

    size_t write_a = 0;
    for (size_t i = 0; i < g_state.attendance_count; ++i) {
        if (str_casecmp_local(g_state.attendance[i].subject_code, code) != 0) {
            g_state.attendance[write_a++] = g_state.attendance[i];
        }
    }
    g_state.attendance_count = write_a;

    storage_save_subjects(&g_state);
    storage_save_enrollments(&g_state);
    storage_save_attendance(&g_state);
    send_json(client, 200, "OK", "{\"message\":\"Subject and associated records removed.\"}");
}

static void handle_get_subject_enrollments(socket_t client, const char *code) {
    const Subject *sub = subject_find_by_code(&g_state, code);
    if (!sub) {
        send_error_json(client, 404, "Not Found", "Subject not found.");
        return;
    }
    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "[");
    int first = 1;
    for (size_t i = 0; i < g_state.enrollment_count; ++i) {
        if (str_casecmp_local(g_state.enrollments[i].subject_code, sub->code) != 0) continue;
        const Student *st = student_find_by_id(&g_state, g_state.enrollments[i].student_id);
        if (!st) continue;
        if (!first) jbuf_append(&jb, ",");
        first = 0;
        jbuf_append(&jb, "{\"studentId\":"); jbuf_append_str(&jb, st->id);
        jbuf_append(&jb, ",\"studentName\":"); jbuf_append_str(&jb, st->name);
        jbuf_append(&jb, ",\"department\":"); jbuf_append_str(&jb, st->department);
        jbuf_appendf(&jb, ",\"semester\":%d,\"section\":", st->semester);
        jbuf_append_str(&jb, st->section);
        jbuf_append(&jb, "}");
    }
    jbuf_append(&jb, "]");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_enrollments(socket_t client, const char *body) {
    char mode[16], code[MAX_SUBJ_CODE_LEN];
    if (!json_get_string(body, "subjectCode", code, sizeof(code))) {
        send_error_json(client, 400, "Bad Request", "subjectCode is required.");
        return;
    }
    str_to_upper(code);
    const Subject *sub = subject_find_by_code(&g_state, code);
    if (!sub) {
        send_error_json(client, 404, "Not Found", "Subject not found.");
        return;
    }
    if (!json_get_string(body, "mode", mode, sizeof(mode))) {
        snprintf(mode, sizeof(mode), "student");
    }

    if (str_casecmp_local(mode, "group") == 0) {
        char dept[MAX_DEPT_LEN], sec[MAX_SECTION_LEN];
        if (!json_get_string(body, "department", dept, sizeof(dept)) || dept[0] == '\0') {
            snprintf(dept, sizeof(dept), "ALL");
        }
        str_to_upper(dept);
        json_get_string(body, "section", sec, sizeof(sec));
        str_to_upper(sec);

        int added = 0, skipped = 0;
        for (size_t i = 0; i < g_state.student_count; ++i) {
            const Student *st = &g_state.students[i];
            if (st->semester != sub->semester) continue;
            if (str_casecmp_local(dept, "ALL") != 0 &&
                str_casecmp_local(st->department, dept) != 0) continue;
            if (sec[0] != '\0' && str_casecmp_local(st->section, sec) != 0) continue;
            int r = enrollment_add(&g_state, st->id, sub->code);
            if (r == 1) added++;
            else if (r == 0) skipped++;
        }
        JsonBuf jb;
        jbuf_init(&jb);
        jbuf_appendf(&jb, "{\"added\":%d,\"skipped\":%d,\"message\":\"Group assignment completed.\"}",
                     added, skipped);
        send_json(client, 200, "OK", jb.data);
        jbuf_free(&jb);
    } else {
        char sid[MAX_ID_LEN];
        if (!json_get_string(body, "studentId", sid, sizeof(sid))) {
            send_error_json(client, 400, "Bad Request", "studentId is required.");
            return;
        }
        str_to_upper(sid);
        int res = enrollment_add(&g_state, sid, sub->code);
        if (res == 1) send_json(client, 201, "Created", "{\"message\":\"Student assigned to subject.\"}");
        else if (res == 0) send_error_json(client, 409, "Conflict", "Student is already enrolled in this subject.");
        else if (res == -2) send_error_json(client, 400, "Bad Request", "Semester mismatch between student and subject.");
        else send_error_json(client, 404, "Not Found", "Student or subject not found.");
    }
}

static void handle_unassign_enrollment(socket_t client, const char *body) {
    char sid[MAX_ID_LEN], code[MAX_SUBJ_CODE_LEN];
    if (!json_get_string(body, "studentId", sid, sizeof(sid)) ||
        !json_get_string(body, "subjectCode", code, sizeof(code))) {
        send_error_json(client, 400, "Bad Request", "studentId and subjectCode are required.");
        return;
    }
    str_to_upper(sid);
    str_to_upper(code);
    if (enrollment_remove(&g_state, sid, code)) {
        send_json(client, 200, "OK", "{\"message\":\"Student unassigned from subject.\"}");
    } else {
        send_error_json(client, 404, "Not Found", "Enrollment not found.");
    }
}

static void handle_get_attendance(socket_t client, const char *query, const AuthSession *sess) {
    char sid[MAX_ID_LEN] = "", code[MAX_SUBJ_CODE_LEN] = "", date[MAX_DATE_LEN] = "";
    get_query_param(query, "studentId", sid, sizeof(sid));
    get_query_param(query, "subjectCode", code, sizeof(code));
    get_query_param(query, "date", date, sizeof(date));
    if (sess->role == ROLE_STUDENT) {
        snprintf(sid, sizeof(sid), "%s", sess->student_id);
    }

    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "[");
    int first = 1;
    for (size_t i = g_state.attendance_count; i > 0; --i) {
        const AttendanceRecord *r = &g_state.attendance[i - 1];
        if (sid[0] != '\0' && str_casecmp_local(r->student_id, sid) != 0) continue;
        if (code[0] != '\0' && str_casecmp_local(r->subject_code, code) != 0) continue;
        if (date[0] != '\0' && strcmp(r->date, date) != 0) continue;
        const Student *st = student_find_by_id(&g_state, r->student_id);
        const Subject *sub = subject_find_by_code(&g_state, r->subject_code);
        if (!first) jbuf_append(&jb, ",");
        first = 0;
        jbuf_appendf(&jb, "{\"id\":%d,\"studentId\":", r->id);
        jbuf_append_str(&jb, r->student_id);
        jbuf_append(&jb, ",\"studentName\":");
        jbuf_append_str(&jb, st ? st->name : "Unknown");
        jbuf_append(&jb, ",\"subjectCode\":");
        jbuf_append_str(&jb, r->subject_code);
        jbuf_append(&jb, ",\"subjectName\":");
        jbuf_append_str(&jb, sub ? sub->name : "Unknown");
        jbuf_append(&jb, ",\"date\":");
        jbuf_append_str(&jb, r->date);
        jbuf_appendf(&jb, ",\"sessionNo\":%d,\"status\":%d,\"statusLabel\":",
                     r->session_no, (int)r->status);
        jbuf_append_str(&jb, attendance_status_label(r->status));
        jbuf_append(&jb, "}");
    }
    jbuf_append(&jb, "]");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_attendance(socket_t client, const char *body) {
    const char *arr = json_find_array_start(body, "records");
    if (arr) {
        char code[MAX_SUBJ_CODE_LEN], date[MAX_DATE_LEN];
        int session_no = 1;
        if (!json_get_string(body, "subjectCode", code, sizeof(code)) ||
            !json_get_string(body, "date", date, sizeof(date)) ||
            !json_get_int(body, "sessionNo", &session_no)) {
            send_error_json(client, 400, "Bad Request", "subjectCode, date, sessionNo, and records[] are required.");
            return;
        }
        str_to_upper(code);
        if (!is_valid_date(date)) {
            send_error_json(client, 400, "Bad Request", "Invalid date format (expected YYYY-MM-DD).");
            return;
        }
        int recorded = 0, duplicates = 0, errors = 0;
        char obj[512];
        const char *cur = arr;
        while ((cur = json_next_object(cur, obj, sizeof(obj))) != NULL) {
            char sid[MAX_ID_LEN];
            int st_int = 0;
            if (!json_get_string(obj, "studentId", sid, sizeof(sid)) ||
                !json_get_int(obj, "status", &st_int) ||
                st_int < 0 || st_int > 2) {
                errors++;
                continue;
            }
            str_to_upper(sid);
            int res = attendance_add_record(&g_state, sid, code, date, session_no, (AttendanceStatus)st_int);
            if (res == 1) recorded++;
            else if (res == 0) duplicates++;
            else errors++;
        }
        storage_save_attendance(&g_state);
        JsonBuf jb;
        jbuf_init(&jb);
        jbuf_appendf(&jb, "{\"recorded\":%d,\"duplicates\":%d,\"errors\":%d}",
                     recorded, duplicates, errors);
        send_json(client, 200, "OK", jb.data);
        jbuf_free(&jb);
        return;
    }

    /* Single record mode */
    char sid[MAX_ID_LEN], code[MAX_SUBJ_CODE_LEN], date[MAX_DATE_LEN];
    int session_no = 1, st_int = 0;
    if (!json_get_string(body, "studentId", sid, sizeof(sid)) ||
        !json_get_string(body, "subjectCode", code, sizeof(code)) ||
        !json_get_string(body, "date", date, sizeof(date)) ||
        !json_get_int(body, "sessionNo", &session_no) ||
        !json_get_int(body, "status", &st_int) || st_int < 0 || st_int > 2) {
        send_error_json(client, 400, "Bad Request", "Invalid attendance payload.");
        return;
    }
    str_to_upper(sid);
    str_to_upper(code);
    int res = attendance_add_record(&g_state, sid, code, date, session_no, (AttendanceStatus)st_int);
    if (res == 1) {
        storage_save_attendance(&g_state);
        send_json(client, 201, "Created", "{\"message\":\"Attendance recorded.\"}");
    } else if (res == 0) {
        send_error_json(client, 409, "Conflict", "Duplicate attendance entry for this student, subject, date, and session.");
    } else if (res == -2) {
        send_error_json(client, 400, "Bad Request", "Student is not enrolled in this subject.");
    } else if (res == -3) {
        send_error_json(client, 400, "Bad Request", "Invalid date format (YYYY-MM-DD).");
    } else {
        send_error_json(client, 404, "Not Found", "Student or subject not found.");
    }
}

static void handle_put_attendance(socket_t client, int rec_id, const char *body) {
    int idx = attendance_find_index_by_id(&g_state, rec_id);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "Attendance record not found.");
        return;
    }
    int st_int = 0;
    if (!json_get_int(body, "status", &st_int) || st_int < 0 || st_int > 2) {
        send_error_json(client, 400, "Bad Request", "Valid status (0=Present, 1=Absent, 2=On-Duty) required.");
        return;
    }
    g_state.attendance[idx].status = (AttendanceStatus)st_int;
    storage_save_attendance(&g_state);
    send_json(client, 200, "OK", "{\"message\":\"Attendance record updated.\"}");
}

static void handle_delete_attendance(socket_t client, int rec_id) {
    int idx = attendance_find_index_by_id(&g_state, rec_id);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "Attendance record not found.");
        return;
    }
    for (size_t i = (size_t)idx; i + 1 < g_state.attendance_count; ++i) {
        g_state.attendance[i] = g_state.attendance[i + 1];
    }
    g_state.attendance_count--;
    storage_save_attendance(&g_state);
    send_json(client, 200, "OK", "{\"message\":\"Attendance record deleted.\"}");
}

static void handle_get_od_requests(socket_t client, const char *query, const AuthSession *sess) {
    char sid[MAX_ID_LEN] = "", status_filter[24] = "";
    get_query_param(query, "studentId", sid, sizeof(sid));
    get_query_param(query, "status", status_filter, sizeof(status_filter));
    if (sess->role == ROLE_STUDENT) {
        snprintf(sid, sizeof(sid), "%s", sess->student_id);
    }

    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "[");
    int first = 1;
    for (size_t i = g_state.od_request_count; i > 0; --i) {
        const ODRequest *r = &g_state.od_requests[i - 1];
        if (sid[0] != '\0' && str_casecmp_local(r->student_id, sid) != 0) continue;
        if (status_filter[0] != '\0' &&
            str_casecmp_local(od_status_label(r->status), status_filter) != 0) {
            continue;
        }
        const Student *st = student_find_by_id(&g_state, r->student_id);
        const Subject *sub = subject_find_by_code(&g_state, r->subject_code);
        if (!first) jbuf_append(&jb, ",");
        first = 0;
        jbuf_appendf(&jb, "{\"id\":%d,\"studentId\":", r->id);
        jbuf_append_str(&jb, r->student_id);
        jbuf_append(&jb, ",\"studentName\":");
        jbuf_append_str(&jb, st ? st->name : "Unknown");
        jbuf_append(&jb, ",\"department\":");
        jbuf_append_str(&jb, st ? st->department : "");
        jbuf_append(&jb, ",\"subjectCode\":");
        jbuf_append_str(&jb, r->subject_code);
        jbuf_append(&jb, ",\"subjectName\":");
        jbuf_append_str(&jb, sub ? sub->name : "");
        jbuf_append(&jb, ",\"date\":");
        jbuf_append_str(&jb, r->date);
        jbuf_appendf(&jb, ",\"sessionNo\":%d,\"reason\":", r->session_no);
        jbuf_append_str(&jb, r->reason);
        jbuf_append(&jb, ",\"status\":");
        jbuf_append_str(&jb, od_status_label(r->status));
        jbuf_append(&jb, ",\"reviewedBy\":");
        jbuf_append_str(&jb, r->reviewed_by);
        jbuf_append(&jb, ",\"reviewNote\":");
        jbuf_append_str(&jb, r->review_note);
        jbuf_append(&jb, ",\"createdAt\":");
        jbuf_append_str(&jb, r->created_at);
        jbuf_append(&jb, "}");
    }
    jbuf_append(&jb, "]");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_od_request(socket_t client, const char *body, const AuthSession *sess) {
    char sid[MAX_ID_LEN] = "", code[MAX_SUBJ_CODE_LEN] = "", date[MAX_DATE_LEN] = "", reason[128] = "";
    int session_no = 1;

    if (sess->role == ROLE_STUDENT) {
        snprintf(sid, sizeof(sid), "%s", sess->student_id);
    } else if (!json_get_string(body, "studentId", sid, sizeof(sid))) {
        send_error_json(client, 400, "Bad Request", "studentId is required.");
        return;
    }

    if (!json_get_string(body, "subjectCode", code, sizeof(code)) ||
        !json_get_string(body, "date", date, sizeof(date)) ||
        !json_get_int(body, "sessionNo", &session_no) ||
        !json_get_string(body, "reason", reason, sizeof(reason))) {
        send_error_json(client, 400, "Bad Request", "subjectCode, date, sessionNo, and reason are required.");
        return;
    }
    str_trim(sid); str_to_upper(sid);
    str_trim(code); str_to_upper(code);
    str_trim(date);
    str_trim(reason);

    int new_id = 0;
    int res = od_submit_request(&g_state, sid, code, date, session_no, reason, &new_id);
    if (res == 1) {
        JsonBuf jb;
        jbuf_init(&jb);
        jbuf_appendf(&jb, "{\"id\":%d,\"message\":\"On-Duty request submitted for faculty/admin approval.\"}", new_id);
        send_json(client, 201, "Created", jb.data);
        jbuf_free(&jb);
    } else if (res == 0) {
        send_error_json(client, 409, "Conflict", "An active or approved OD request already exists for this session.");
    } else if (res == -2) {
        send_error_json(client, 400, "Bad Request", "Student is not enrolled in this subject.");
    } else if (res == -3) {
        send_error_json(client, 400, "Bad Request", "Invalid date, session number (1-10), or empty reason.");
    } else if (res == -4) {
        send_error_json(client, 409, "Conflict", "Attendance is already marked On-Duty for this session.");
    } else if (res == -1) {
        send_error_json(client, 404, "Not Found", "Student or subject not found.");
    } else {
        send_error_json(client, 500, "Internal Server Error", "Failed to save OD request.");
    }
}

static void handle_put_od_review(socket_t client, int req_id, const char *body, const AuthSession *sess) {
    char action[16] = "", note[128] = "";
    if (!json_get_string(body, "action", action, sizeof(action))) {
        send_error_json(client, 400, "Bad Request", "action ('APPROVE' or 'REJECT') is required.");
        return;
    }
    json_get_string(body, "reviewNote", note, sizeof(note));
    str_trim(note);

    ODRequestStatus dec;
    if (str_casecmp_local(action, "APPROVE") == 0) dec = OD_APPROVED;
    else if (str_casecmp_local(action, "REJECT") == 0) dec = OD_REJECTED;
    else {
        send_error_json(client, 400, "Bad Request", "Invalid action. Use APPROVE or REJECT.");
        return;
    }

    int res = od_review_request(&g_state, req_id, dec, sess->full_name, note);
    if (res == 1) {
        send_json(client, 200, "OK",
                  dec == OD_APPROVED
                      ? "{\"message\":\"OD request approved and attendance updated to On-Duty.\"}"
                      : "{\"message\":\"OD request rejected.\"}");
    } else if (res == 0) {
        send_error_json(client, 404, "Not Found", "OD request not found.");
    } else if (res == -1) {
        send_error_json(client, 409, "Conflict", "Only PENDING OD requests can be reviewed.");
    } else {
        send_error_json(client, 500, "Internal Server Error", "Failed to update OD request or attendance.");
    }
}

static void handle_delete_od_request(socket_t client, int req_id, const AuthSession *sess) {
    int idx = od_find_index_by_id(&g_state, req_id);
    if (idx < 0) {
        send_error_json(client, 404, "Not Found", "OD request not found.");
        return;
    }
    if (sess->role == ROLE_STUDENT &&
        str_casecmp_local(g_state.od_requests[idx].student_id, sess->student_id) != 0) {
        send_error_json(client, 403, "Forbidden", "You can only cancel your own OD requests.");
        return;
    }
    int res = od_cancel_request(&g_state, req_id);
    if (res == 1) {
        send_json(client, 200, "OK", "{\"message\":\"OD request cancelled.\"}");
    } else if (res == -1) {
        send_error_json(client, 409, "Conflict", "Only PENDING OD requests can be cancelled.");
    } else {
        send_error_json(client, 500, "Internal Server Error", "Failed to cancel OD request.");
    }
}

static void append_eligibility_item_json(JsonBuf *jb, const Student *st, const Subject *sub,
                                         const SubjectEligibility *se) {
    jbuf_append(jb, "{\"studentId\":"); jbuf_append_str(jb, st->id);
    jbuf_append(jb, ",\"studentName\":"); jbuf_append_str(jb, st->name);
    jbuf_append(jb, ",\"department\":"); jbuf_append_str(jb, st->department);
    jbuf_appendf(jb, ",\"semester\":%d,\"section\":", st->semester);
    jbuf_append_str(jb, st->section);
    jbuf_append(jb, ",\"subjectCode\":"); jbuf_append_str(jb, se->subject_code);
    jbuf_append(jb, ",\"subjectName\":"); jbuf_append_str(jb, sub ? sub->name : "");
    jbuf_appendf(jb,
        ",\"present\":%d,\"absent\":%d,\"onDuty\":%d,"
        "\"attended\":%d,\"conducted\":%d,\"planned\":%d,\"remaining\":%d,"
        "\"currentPct\":%.2f,\"maxPossiblePct\":%.2f,"
        "\"classesNeeded\":%d,\"safeSkipsLeft\":%d,"
        "\"hasData\":%s,\"isEligible\":%s,\"isRecoverable\":%s,"
        "\"riskLevel\":",
        se->present_count, se->absent_count, se->on_duty_count,
        se->attended_effective, se->conducted_effective, se->planned_classes, se->remaining_classes,
        se->current_pct, se->max_possible_pct,
        se->classes_needed, se->safe_skips_left,
        se->has_data ? "true" : "false",
        se->is_eligible ? "true" : "false",
        se->is_recoverable ? "true" : "false");
    jbuf_append_str(jb, eligibility_risk_label(se->risk_level));
    jbuf_append(jb, ",\"explanation\":");
    jbuf_append_str(jb, se->explanation);
    jbuf_append(jb, "}");
}

static void handle_get_eligibility(socket_t client, const char *query, const AuthSession *sess) {
    char sid[MAX_ID_LEN] = "", code[MAX_SUBJ_CODE_LEN] = "", risk_filter[24] = "";
    get_query_param(query, "studentId", sid, sizeof(sid));
    get_query_param(query, "subjectCode", code, sizeof(code));
    get_query_param(query, "risk", risk_filter, sizeof(risk_filter));
    if (sess->role == ROLE_STUDENT) {
        snprintf(sid, sizeof(sid), "%s", sess->student_id);
    }

    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "[");
    int first = 1;
    for (size_t i = 0; i < g_state.enrollment_count; ++i) {
        const Enrollment *e = &g_state.enrollments[i];
        if (sid[0] != '\0' && str_casecmp_local(e->student_id, sid) != 0) continue;
        if (code[0] != '\0' && str_casecmp_local(e->subject_code, code) != 0) continue;

        const Student *st = student_find_by_id(&g_state, e->student_id);
        const Subject *sub = subject_find_by_code(&g_state, e->subject_code);
        SubjectEligibility se;
        if (!st || !eligibility_calculate_subject(&g_state, e->student_id, e->subject_code, &se)) {
            continue;
        }
        if (risk_filter[0] != '\0' &&
            str_casecmp_local(eligibility_risk_label(se.risk_level), risk_filter) != 0) {
            continue;
        }
        if (!first) jbuf_append(&jb, ",");
        first = 0;
        append_eligibility_item_json(&jb, st, sub, &se);
    }
    jbuf_append(&jb, "]");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_post_recovery_simulate(socket_t client, const char *body, const AuthSession *sess) {
    char sid[MAX_ID_LEN], code[MAX_SUBJ_CODE_LEN];
    int fut_att = 0, fut_miss = 0;
    if (!json_get_string(body, "studentId", sid, sizeof(sid)) ||
        !json_get_string(body, "subjectCode", code, sizeof(code))) {
        send_error_json(client, 400, "Bad Request", "studentId and subjectCode are required.");
        return;
    }
    str_to_upper(sid);
    str_to_upper(code);
    if (sess->role == ROLE_STUDENT && str_casecmp_local(sid, sess->student_id) != 0) {
        send_error_json(client, 403, "Forbidden", "Students can only simulate their own attendance.");
        return;
    }
    json_get_int(body, "futureAttend", &fut_att);
    json_get_int(body, "futureMiss", &fut_miss);
    if (fut_att < 0) fut_att = 0;
    if (fut_miss < 0) fut_miss = 0;

    const Student *st = student_find_by_id(&g_state, sid);
    const Subject *sub = subject_find_by_code(&g_state, code);
    if (!st || !sub || !enrollment_exists(&g_state, st->id, sub->code)) {
        send_error_json(client, 404, "Not Found", "Student is not enrolled in this subject.");
        return;
    }

    SubjectEligibility se;
    eligibility_calculate_subject(&g_state, st->id, sub->code, &se);

    double thr = g_state.settings.min_attendance_pct;
    int new_att = se.attended_effective + fut_att;
    int new_cond = se.conducted_effective + fut_att + fut_miss;
    double sim_pct = new_cond > 0 ? (100.0 * (double)new_att / (double)new_cond) : 0.0;
    int sim_elig = (new_cond > 0 && sim_pct + 1e-9 >= thr);

    int rem = se.remaining_classes;
    int scen_att[3] = {rem, (rem * 3) / 4, rem / 2};
    const char *scen_labels[3] = {
        "Best Case (Attend 100% remaining)",
        "Moderate (Attend 75% remaining)",
        "Half (Attend 50% remaining)"
    };

    JsonBuf jb;
    jbuf_init(&jb);
    jbuf_append(&jb, "{\"current\":");
    append_eligibility_item_json(&jb, st, sub, &se);
    jbuf_appendf(&jb,
        ",\"simulation\":{\"futureAttend\":%d,\"futureMiss\":%d,"
        "\"projectedAttended\":%d,\"projectedConducted\":%d,"
        "\"projectedPct\":%.2f,\"isEligible\":%s},\"scenarios\":[",
        fut_att, fut_miss, new_att, new_cond, sim_pct, sim_elig ? "true" : "false");

    for (int i = 0; i < 3; ++i) {
        int p_att = se.attended_effective + scen_att[i];
        int p_cond = se.conducted_effective + rem;
        double p_pct = p_cond > 0 ? (100.0 * (double)p_att / (double)p_cond) : 0.0;
        if (i > 0) jbuf_append(&jb, ",");
        jbuf_append(&jb, "{\"label\":");
        jbuf_append_str(&jb, scen_labels[i]);
        jbuf_appendf(&jb, ",\"attended\":%d,\"conducted\":%d,\"pct\":%.2f,\"eligible\":%s}",
                     p_att, p_cond, p_pct, (p_cond > 0 && p_pct + 1e-9 >= thr) ? "true" : "false");
    }
    jbuf_append(&jb, "]}");
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static void handle_get_csv_report(socket_t client, const char *query, const AuthSession *sess) {
    char type[32] = "eligibility", filter_val[64] = "";
    get_query_param(query, "type", type, sizeof(type));
    if (sess->role == ROLE_STUDENT && str_casecmp_local(type, "eligibility") != 0) {
        send_error_json(client, 403, "Forbidden", "Students can only export their own eligibility CSV.");
        return;
    }

    char today[16];
    get_current_date(today, sizeof(today));

    JsonBuf csv;
    jbuf_init(&csv);

    if (str_casecmp_local(type, "risk") == 0) {
        jbuf_append(&csv, "ReportDate,StudentID,StudentName,Department,SubjectCode,CurrentPct,MaxPossiblePct,RiskLevel,Explanation\n");
        for (size_t i = 0; i < g_state.enrollment_count; ++i) {
            const Enrollment *e = &g_state.enrollments[i];
            const Student *st = student_find_by_id(&g_state, e->student_id);
            SubjectEligibility se;
            if (!st || !eligibility_calculate_subject(&g_state, e->student_id, e->subject_code, &se)) continue;
            if (se.risk_level == RISK_SAFE) continue;
            jbuf_appendf(&csv, "%s,\"%s\",\"%s\",\"%s\",\"%s\",%.2f,%.2f,%s,\"%s\"\n",
                         today, st->id, st->name, st->department, se.subject_code,
                         se.current_pct, se.max_possible_pct,
                         eligibility_risk_label(se.risk_level), se.explanation);
        }
    } else if (str_casecmp_local(type, "recovery") == 0) {
        jbuf_append(&csv, "ReportDate,StudentID,StudentName,SubjectCode,Attended,Conducted,Remaining,CurrentPct,MaxPossiblePct,ClassesNeeded,SafeSkipsLeft,Recoverable\n");
        for (size_t i = 0; i < g_state.enrollment_count; ++i) {
            const Enrollment *e = &g_state.enrollments[i];
            const Student *st = student_find_by_id(&g_state, e->student_id);
            SubjectEligibility se;
            if (!st || !eligibility_calculate_subject(&g_state, e->student_id, e->subject_code, &se)) continue;
            jbuf_appendf(&csv, "%s,\"%s\",\"%s\",\"%s\",%d,%d,%d,%.2f,%.2f,%d,%d,%s\n",
                         today, st->id, st->name, se.subject_code,
                         se.attended_effective, se.conducted_effective, se.remaining_classes,
                         se.current_pct, se.max_possible_pct,
                         se.is_recoverable ? se.classes_needed : -1, se.safe_skips_left,
                         se.is_recoverable ? "YES" : "NO");
        }
    } else if (str_casecmp_local(type, "class_summary") == 0) {
        jbuf_append(&csv, "ReportDate,StudentID,StudentName,Department,Year,Semester,Section,OverallAttended,OverallConducted,OverallPct,OverallRisk\n");
        for (size_t i = 0; i < g_state.student_count; ++i) {
            const Student *st = &g_state.students[i];
            int att = 0, cond = 0, rem = 0;
            double pct = 0.0;
            RiskLevel r = RISK_SAFE;
            eligibility_calculate_student_overall(&g_state, st->id, &att, &cond, &rem, &pct, &r);
            jbuf_appendf(&csv, "%s,\"%s\",\"%s\",\"%s\",%d,%d,\"%s\",%d,%d,%.2f,%s\n",
                         today, st->id, st->name, st->department, st->year, st->semester, st->section,
                         att, cond, pct, eligibility_risk_label(r));
        }
    } else {
        get_query_param(query, "studentId", filter_val, sizeof(filter_val));
        if (sess->role == ROLE_STUDENT) {
            snprintf(filter_val, sizeof(filter_val), "%s", sess->student_id);
        }
        jbuf_append(&csv, "ReportDate,StudentID,StudentName,Department,SubjectCode,Attended,Conducted,Percentage,Eligible,RiskLevel,Explanation\n");
        for (size_t i = 0; i < g_state.enrollment_count; ++i) {
            const Enrollment *e = &g_state.enrollments[i];
            if (filter_val[0] != '\0' && str_casecmp_local(e->student_id, filter_val) != 0) continue;
            const Student *st = student_find_by_id(&g_state, e->student_id);
            SubjectEligibility se;
            if (!st || !eligibility_calculate_subject(&g_state, e->student_id, e->subject_code, &se)) continue;
            jbuf_appendf(&csv, "%s,\"%s\",\"%s\",\"%s\",\"%s\",%d,%d,%.2f,%s,%s,\"%s\"\n",
                         today, st->id, st->name, st->department, se.subject_code,
                         se.attended_effective, se.conducted_effective, se.current_pct,
                         se.is_eligible ? "YES" : "NO",
                         eligibility_risk_label(se.risk_level), se.explanation);
        }
    }

    send_response(client, 200, "OK", "text/csv; charset=utf-8", csv.data, csv.len);
    jbuf_free(&csv);
}

static void handle_put_settings(socket_t client, const char *body) {
    double dval = 0.0;
    int ival = 0;
    if (json_get_double(body, "minAttendancePct", &dval) && dval >= 10.0 && dval <= 100.0) {
        g_state.settings.min_attendance_pct = dval;
    }
    if (json_get_double(body, "safeMarginPct", &dval) && dval >= 0.0 && dval <= 40.0) {
        g_state.settings.safe_margin_pct = dval;
    }
    if (json_get_double(body, "warningBelowMarginPct", &dval) && dval >= 0.0 && dval <= 40.0) {
        g_state.settings.warning_below_margin_pct = dval;
    }
    if (json_get_int(body, "odPolicy", &ival) && ival >= 0 && ival <= 2) {
        g_state.settings.od_policy = (OnDutyPolicy)ival;
    }
    if (json_get_int(body, "defaultPlannedClasses", &ival) && ival >= 1 && ival <= 300) {
        g_state.settings.default_planned_classes = ival;
    }
    storage_save_settings(&g_state);

    JsonBuf jb;
    jbuf_init(&jb);
    append_settings_json(&jb, &g_state.settings);
    send_json(client, 200, "OK", jb.data);
    jbuf_free(&jb);
}

static const char *mime_for_path(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (strcmp(dot, ".html") == 0) return "text/html; charset=utf-8";
    if (strcmp(dot, ".js") == 0) return "application/javascript; charset=utf-8";
    if (strcmp(dot, ".css") == 0) return "text/css; charset=utf-8";
    if (strcmp(dot, ".svg") == 0) return "image/svg+xml";
    if (strcmp(dot, ".png") == 0) return "image/png";
    if (strcmp(dot, ".json") == 0) return "application/json";
    return "application/octet-stream";
}

static void handle_static_file(socket_t client, const char *req_path) {
    if (strstr(req_path, "..") != NULL) {
        send_error_json(client, 403, "Forbidden", "Invalid path.");
        return;
    }
    char file_path[512];
    if (strcmp(req_path, "/") == 0) {
        snprintf(file_path, sizeof(file_path), "web/dist/index.html");
    } else {
        snprintf(file_path, sizeof(file_path), "web/dist%s", req_path);
    }

    FILE *fp = fopen(file_path, "rb");
    if (!fp) {
        /* SPA fallback to index.html if built */
        fp = fopen("web/dist/index.html", "rb");
        if (!fp) {
            send_error_json(client, 404, "Not Found", "Frontend not built yet. Run Vite dev server or npm run build in web/.");
            return;
        }
        snprintf(file_path, sizeof(file_path), "web/dist/index.html");
    }

    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz <= 0 || sz > 16 * 1024 * 1024) {
        fclose(fp);
        send_error_json(client, 500, "Internal Server Error", "Invalid static file size.");
        return;
    }
    char *buf = malloc((size_t)sz);
    if (!buf) {
        fclose(fp);
        send_error_json(client, 500, "Internal Server Error", "Out of memory.");
        return;
    }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    send_response(client, 200, "OK", mime_for_path(file_path), buf, n);
    free(buf);
}

static void route_request(socket_t client, const char *method, const char *full_path,
                          const char *auth_token, const char *body) {
    char path[256] = "";
    char query[512] = "";
    const char *qmark = strchr(full_path, '?');
    if (qmark) {
        size_t plen = (size_t)(qmark - full_path);
        if (plen >= sizeof(path)) plen = sizeof(path) - 1;
        memcpy(path, full_path, plen);
        path[plen] = '\0';
        snprintf(query, sizeof(query), "%s", qmark + 1);
    } else {
        snprintf(path, sizeof(path), "%s", full_path);
    }

    if (strcmp(method, "OPTIONS") == 0) {
        send_response(client, 204, "No Content", "text/plain", "", 0);
        return;
    }

    if (strncmp(path, "/api/", 5) != 0) {
        handle_static_file(client, path);
        return;
    }

    /* Public endpoints */
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/health") == 0) {
        handle_get_health(client);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/auth/login") == 0) {
        handle_post_login(client, body);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/auth/register") == 0) {
        handle_post_register(client, body);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/auth/test-login") == 0) {
        handle_post_test_login(client, body);
        return;
    }

    /* Resolve session token from Authorization header or ?token= query param */
    char token_buf[64] = "";
    if (auth_token && auth_token[0] != '\0') {
        snprintf(token_buf, sizeof(token_buf), "%s", auth_token);
    } else {
        get_query_param(query, "token", token_buf, sizeof(token_buf));
    }
    const AuthSession *sess = find_session(token_buf);
    if (!sess) {
        send_error_json(client, 401, "Unauthorized", "Authentication required. Please log in.");
        return;
    }

    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/auth/logout") == 0) {
        invalidate_session(token_buf);
        send_json(client, 200, "OK", "{\"message\":\"Logged out.\"}");
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/auth/me") == 0) {
        JsonBuf jb;
        jbuf_init(&jb);
        jbuf_append(&jb, "{\"username\":"); jbuf_append_str(&jb, sess->username);
        jbuf_append(&jb, ",\"fullName\":"); jbuf_append_str(&jb, sess->full_name);
        jbuf_append(&jb, ",\"role\":"); jbuf_append_str(&jb, sess->role == ROLE_ADMIN ? "ADMIN" : "STUDENT");
        jbuf_append(&jb, ",\"studentId\":"); jbuf_append_str(&jb, sess->student_id);
        jbuf_append(&jb, "}");
        send_json(client, 200, "OK", jb.data);
        jbuf_free(&jb);
        return;
    }

    /* Routes accessible to both ADMIN and STUDENT (student-scoped in handlers) */
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/students") == 0) {
        handle_get_students(client, sess);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/subjects") == 0) {
        handle_get_subjects(client);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/attendance") == 0) {
        handle_get_attendance(client, query, sess);
        return;
    }
    if (strcmp(method, "GET") == 0 &&
        (strcmp(path, "/api/eligibility") == 0 || strcmp(path, "/api/risk") == 0)) {
        handle_get_eligibility(client, query, sess);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/recovery/simulate") == 0) {
        handle_post_recovery_simulate(client, body, sess);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/reports/csv") == 0) {
        handle_get_csv_report(client, query, sess);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/settings") == 0) {
        JsonBuf jb;
        jbuf_init(&jb);
        append_settings_json(&jb, &g_state.settings);
        send_json(client, 200, "OK", jb.data);
        jbuf_free(&jb);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/od-requests") == 0) {
        handle_get_od_requests(client, query, sess);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/od-requests") == 0) {
        handle_post_od_request(client, body, sess);
        return;
    }
    if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/od-requests/", 17) == 0) {
        int req_id = atoi(path + 17);
        handle_delete_od_request(client, req_id, sess);
        return;
    }

    /* All remaining routes require ADMIN / FACULTY role */
    if (sess->role != ROLE_ADMIN) {
        send_error_json(client, 403, "Forbidden", "Administrator or Faculty access required.");
        return;
    }

    if (strcmp(method, "PUT") == 0 && strncmp(path, "/api/od-requests/", 17) == 0) {
        const char *sub = path + 17;
        const char *slash = strchr(sub, '/');
        if (slash && strcmp(slash, "/review") == 0) {
            int req_id = atoi(sub);
            handle_put_od_review(client, req_id, body, sess);
            return;
        }
    }

    if (strcmp(method, "GET") == 0 &&
        (strcmp(path, "/api/dashboard") == 0 || strcmp(path, "/api/analytics") == 0)) {
        handle_get_analytics_payload(client);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/students") == 0) {
        handle_post_student(client, body);
    } else if (strcmp(method, "PUT") == 0 && strncmp(path, "/api/students/", 14) == 0) {
        char id[MAX_ID_LEN];
        url_decode(path + 14, id, sizeof(id));
        handle_put_student(client, id, body);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/students/", 14) == 0) {
        char id[MAX_ID_LEN];
        url_decode(path + 14, id, sizeof(id));
        handle_delete_student(client, id);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/subjects") == 0) {
        handle_post_subject(client, body);
    } else if (strcmp(method, "GET") == 0 && strncmp(path, "/api/subjects/", 14) == 0) {
        const char *subpath = path + 14;
        const char *slash = strchr(subpath, '/');
        if (slash && strcmp(slash, "/enrollments") == 0) {
            char code[MAX_SUBJ_CODE_LEN];
            size_t clen = (size_t)(slash - subpath);
            if (clen >= sizeof(code)) clen = sizeof(code) - 1;
            memcpy(code, subpath, clen);
            code[clen] = '\0';
            handle_get_subject_enrollments(client, code);
        } else {
            send_error_json(client, 404, "Not Found", "Endpoint not found.");
        }
    } else if (strcmp(method, "PUT") == 0 && strncmp(path, "/api/subjects/", 14) == 0) {
        char code[MAX_SUBJ_CODE_LEN];
        url_decode(path + 14, code, sizeof(code));
        handle_put_subject(client, code, body);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/subjects/", 14) == 0) {
        char code[MAX_SUBJ_CODE_LEN];
        url_decode(path + 14, code, sizeof(code));
        handle_delete_subject(client, code);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/enrollments") == 0) {
        handle_post_enrollments(client, body);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/enrollments/unassign") == 0) {
        handle_unassign_enrollment(client, body);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/attendance") == 0) {
        handle_post_attendance(client, body);
    } else if (strcmp(method, "PUT") == 0 && strncmp(path, "/api/attendance/", 16) == 0) {
        int rec_id = atoi(path + 16);
        handle_put_attendance(client, rec_id, body);
    } else if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/attendance/", 16) == 0) {
        int rec_id = atoi(path + 16);
        handle_delete_attendance(client, rec_id);
    } else if (strcmp(method, "PUT") == 0 && strcmp(path, "/api/settings") == 0) {
        handle_put_settings(client, body);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/backup") == 0) {
        if (storage_create_backup(&g_state)) {
            send_json(client, 200, "OK", "{\"message\":\"Backup created in data/backups/.\"}");
        } else {
            send_error_json(client, 500, "Internal Server Error", "Backup failed.");
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/restore") == 0) {
        if (storage_restore_backup(&g_state)) {
            send_json(client, 200, "OK", "{\"message\":\"Data restored from backup.\"}");
        } else {
            send_error_json(client, 404, "Not Found", "No valid backup found.");
        }
    } else {
        send_error_json(client, 404, "Not Found", "API endpoint not found.");
    }
}

static void extract_bearer_token(const char *headers, char *out, size_t out_size) {
    out[0] = '\0';
    const char *p = strstr(headers, "Authorization:");
    if (!p) p = strstr(headers, "authorization:");
    if (!p) return;
    p += 14;
    while (*p == ' ' || *p == '\t') p++;
    if (strncmp(p, "Bearer ", 7) == 0 || strncmp(p, "bearer ", 7) == 0) {
        p += 7;
        size_t i = 0;
        while (*p && *p != '\r' && *p != '\n' && *p != ' ' && i + 1 < out_size) {
            out[i++] = *p++;
        }
        out[i] = '\0';
    }
}

static void handle_client(socket_t client) {
    char *buf = malloc(MAX_REQ_BUF);
    if (!buf) {
        CLOSESOCK(client);
        return;
    }
    int total = 0;
    int header_end = -1;
    int content_length = 0;

    while (total < MAX_REQ_BUF - 1) {
        int n = recv(client, buf + total, MAX_REQ_BUF - 1 - total, 0);
        if (n <= 0) break;
        total += n;
        buf[total] = '\0';

        if (header_end < 0) {
            char *sep = strstr(buf, "\r\n\r\n");
            if (sep) {
                header_end = (int)(sep - buf + 4);
                const char *cl = strstr(buf, "Content-Length:");
                if (!cl) cl = strstr(buf, "content-length:");
                if (cl && cl < sep) {
                    content_length = atoi(cl + 15);
                }
            }
        }
        if (header_end >= 0 && total >= header_end + content_length) {
            break;
        }
    }

    if (total > 0 && header_end >= 0) {
        char method[16] = "", path[512] = "", token[64] = "";
        extract_bearer_token(buf, token, sizeof(token));
        if (sscanf(buf, "%15s %511s", method, path) == 2) {
            const char *body = buf + header_end;
            route_request(client, method, path, token, body);
        }
    }

    free(buf);
    CLOSESOCK(client);
}

int main(void) {
    srand((unsigned int)time(NULL));
    app_state_init(&g_state);
    storage_load_all(&g_state);
    ensure_default_admin();

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed.\n");
        return 1;
    }
#endif

    socket_t server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) {
        fprintf(stderr, "Failed to create socket.\n");
        return 1;
    }

    int opt = 1;
    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(SERVER_PORT);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR) {
        fprintf(stderr, "Failed to bind to port %d.\n", SERVER_PORT);
        CLOSESOCK(server_fd);
        return 1;
    }

    if (listen(server_fd, 32) == SOCKET_ERROR) {
        fprintf(stderr, "Listen failed.\n");
        CLOSESOCK(server_fd);
        return 1;
    }

    printf("%s REST API Server v%s listening on http://localhost:%d\n",
           APP_NAME, APP_VERSION, SERVER_PORT);
    printf("Loaded %zu student(s), %zu subject(s), %zu enrollment(s), %zu attendance record(s).\n",
           g_state.student_count, g_state.subject_count,
           g_state.enrollment_count, g_state.attendance_count);
    fflush(stdout);

    while (1) {
        socket_t client = accept(server_fd, NULL, NULL);
        if (client == INVALID_SOCKET) continue;
        handle_client(client);
    }

    CLOSESOCK(server_fd);
#ifdef _WIN32
    WSACleanup();
#endif
    app_state_free(&g_state);
    return 0;
}

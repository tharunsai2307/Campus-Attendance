#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>

#define APP_NAME "Campus Attendance and Eligibility Analyzer"
#define APP_VERSION "1.0.0"

#define MAX_ID_LEN 20
#define MAX_NAME_LEN 64
#define MAX_DEPT_LEN 32
#define MAX_SECTION_LEN 16
#define MAX_EMAIL_LEN 64
#define MAX_SUBJ_CODE_LEN 16
#define MAX_SUBJ_NAME_LEN 64
#define MAX_FACULTY_LEN 64
#define MAX_DATE_LEN 16
#define MAX_PATH_LEN 260

#define DATA_DIR "data"
#define BACKUP_DIR "data/backups"
#define REPORTS_DIR "reports"

#define FILE_STUDENTS "data/students.dat"
#define FILE_SUBJECTS "data/subjects.dat"
#define FILE_ENROLLMENTS "data/enrollments.dat"
#define FILE_ATTENDANCE "data/attendance.dat"
#define FILE_SETTINGS "data/settings.dat"
#define FILE_USERS "data/users.dat"
#define FILE_OD_REQUESTS "data/od_requests.dat"

typedef enum {
    ROLE_ADMIN = 0,
    ROLE_STUDENT = 1
} UserRole;

typedef enum {
    OD_PENDING = 0,
    OD_APPROVED = 1,
    OD_REJECTED = 2
} ODRequestStatus;

typedef enum {
    ATT_PRESENT = 0,
    ATT_ABSENT = 1,
    ATT_ON_DUTY = 2
} AttendanceStatus;

typedef enum {
    OD_COUNT_AS_PRESENT = 0,
    OD_EXCUSED_NEUTRAL = 1,
    OD_COUNT_AS_ABSENT = 2
} OnDutyPolicy;

typedef enum {
    RISK_SAFE = 0,
    RISK_WARNING = 1,
    RISK_CRITICAL = 2,
    RISK_INELIGIBLE = 3
} RiskLevel;

typedef struct {
    char id[MAX_ID_LEN];
    char name[MAX_NAME_LEN];
    char department[MAX_DEPT_LEN];
    int year;
    int semester;
    char section[MAX_SECTION_LEN];
    char email[MAX_EMAIL_LEN];
} Student;

typedef struct {
    char code[MAX_SUBJ_CODE_LEN];
    char name[MAX_SUBJ_NAME_LEN];
    char faculty[MAX_FACULTY_LEN];
    int semester;
    int total_planned_classes;
} Subject;

typedef struct {
    char student_id[MAX_ID_LEN];
    char subject_code[MAX_SUBJ_CODE_LEN];
} Enrollment;

typedef struct {
    int id;
    char student_id[MAX_ID_LEN];
    char subject_code[MAX_SUBJ_CODE_LEN];
    char date[MAX_DATE_LEN]; /* YYYY-MM-DD */
    int session_no;
    AttendanceStatus status;
} AttendanceRecord;

typedef struct {
    double min_attendance_pct;       /* Default: 75.0 */
    double safe_margin_pct;          /* Default: 10.0 (>= 85% is SAFE) */
    double warning_below_margin_pct; /* Default: 5.0  (< 70% is CRITICAL) */
    OnDutyPolicy od_policy;          /* Default: OD_COUNT_AS_PRESENT */
    int default_planned_classes;     /* Default: 40 */
    int use_colors;                  /* 1 = ANSI colors enabled, 0 = plain */
} SystemSettings;

typedef struct {
    char username[MAX_ID_LEN];
    char full_name[MAX_NAME_LEN];
    char password_hash[64];
    UserRole role;
    char student_id[MAX_ID_LEN];
} UserAccount;

typedef struct {
    int id;
    char student_id[MAX_ID_LEN];
    char subject_code[MAX_SUBJ_CODE_LEN];
    char date[MAX_DATE_LEN];
    int session_no;
    char reason[128];
    ODRequestStatus status;
    char reviewed_by[MAX_NAME_LEN];
    char review_note[128];
    char created_at[24];
} ODRequest;

typedef struct {
    Student *students;
    size_t student_count;
    size_t student_cap;

    Subject *subjects;
    size_t subject_count;
    size_t subject_cap;

    Enrollment *enrollments;
    size_t enrollment_count;
    size_t enrollment_cap;

    AttendanceRecord *attendance;
    size_t attendance_count;
    size_t attendance_cap;

    UserAccount *users;
    size_t user_count;
    size_t user_cap;

    ODRequest *od_requests;
    size_t od_request_count;
    size_t od_request_cap;

    int next_attendance_id;
    int next_od_request_id;
    SystemSettings settings;
} AppState;

#endif /* COMMON_H */

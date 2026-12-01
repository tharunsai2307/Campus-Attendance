#include "od_request.h"
#include "attendance.h"
#include "storage.h"
#include "student.h"
#include "subject.h"
#include "utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *od_status_label(ODRequestStatus status) {
    switch (status) {
        case OD_PENDING:  return "PENDING";
        case OD_APPROVED: return "APPROVED";
        case OD_REJECTED: return "REJECTED";
        default:          return "UNKNOWN";
    }
}

int od_find_index_by_id(const AppState *state, int req_id) {
    for (size_t i = 0; i < state->od_request_count; ++i) {
        if (state->od_requests[i].id == req_id) return (int)i;
    }
    return -1;
}

int od_submit_request(AppState *state, const char *student_id, const char *subject_code,
                      const char *date, int session_no, const char *reason, int *out_id) {
    if (!student_find_by_id(state, student_id)) return -1;
    if (!subject_find_by_code(state, subject_code)) return -1;
    if (!enrollment_exists(state, student_id, subject_code)) return -2;
    if (!is_valid_date(date) || session_no < 1 || session_no > 10 ||
        !reason || reason[0] == '\0') {
        return -3;
    }

    /* Check if already marked On-Duty in attendance */
    int att_idx = attendance_find_duplicate(state, student_id, subject_code, date, session_no);
    if (att_idx >= 0 && state->attendance[att_idx].status == ATT_ON_DUTY) {
        return -4;
    }

    /* Prevent duplicate PENDING or APPROVED OD request for the same session */
    for (size_t i = 0; i < state->od_request_count; ++i) {
        const ODRequest *r = &state->od_requests[i];
        if (str_casecmp_local(r->student_id, student_id) == 0 &&
            str_casecmp_local(r->subject_code, subject_code) == 0 &&
            strcmp(r->date, date) == 0 &&
            r->session_no == session_no &&
            (r->status == OD_PENDING || r->status == OD_APPROVED)) {
            return 0;
        }
    }

    if (state->od_request_count == state->od_request_cap) {
        size_t new_cap = state->od_request_cap == 0 ? 32 : state->od_request_cap * 2;
        ODRequest *resized = realloc(state->od_requests, new_cap * sizeof(ODRequest));
        if (!resized) return -5;
        state->od_requests = resized;
        state->od_request_cap = new_cap;
    }

    ODRequest *req = &state->od_requests[state->od_request_count++];
    memset(req, 0, sizeof(*req));
    req->id = state->next_od_request_id++;
    snprintf(req->student_id, sizeof(req->student_id), "%s", student_id);
    snprintf(req->subject_code, sizeof(req->subject_code), "%s", subject_code);
    snprintf(req->date, sizeof(req->date), "%s", date);
    req->session_no = session_no;
    snprintf(req->reason, sizeof(req->reason), "%s", reason);
    req->status = OD_PENDING;
    get_current_timestamp(req->created_at, sizeof(req->created_at));

    if (!storage_save_od_requests(state)) return -5;
    if (out_id) *out_id = req->id;
    return 1;
}

int od_review_request(AppState *state, int req_id, ODRequestStatus decision,
                      const char *reviewer_name, const char *review_note) {
    int idx = od_find_index_by_id(state, req_id);
    if (idx < 0) return 0;

    ODRequest *req = &state->od_requests[idx];
    if (req->status != OD_PENDING) return -1;
    if (decision != OD_APPROVED && decision != OD_REJECTED) return -1;

    req->status = decision;
    snprintf(req->reviewed_by, sizeof(req->reviewed_by), "%s",
             (reviewer_name && reviewer_name[0]) ? reviewer_name : "Administrator");
    if (review_note && review_note[0]) {
        snprintf(req->review_note, sizeof(req->review_note), "%s", review_note);
    }

    if (decision == OD_APPROVED) {
        int att_idx = attendance_find_duplicate(state, req->student_id, req->subject_code,
                                                req->date, req->session_no);
        if (att_idx >= 0) {
            state->attendance[att_idx].status = ATT_ON_DUTY;
        } else {
            int add_res = attendance_add_record(state, req->student_id, req->subject_code,
                                                req->date, req->session_no, ATT_ON_DUTY);
            if (add_res < 0) return -2;
        }
        if (!storage_save_attendance(state)) return -2;
    }

    if (!storage_save_od_requests(state)) return -2;
    return 1;
}

int od_cancel_request(AppState *state, int req_id) {
    int idx = od_find_index_by_id(state, req_id);
    if (idx < 0) return 0;
    if (state->od_requests[idx].status != OD_PENDING) return -1;

    for (size_t i = (size_t)idx; i + 1 < state->od_request_count; ++i) {
        state->od_requests[i] = state->od_requests[i + 1];
    }
    state->od_request_count--;
    return storage_save_od_requests(state) ? 1 : -2;
}

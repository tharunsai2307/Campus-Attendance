#ifndef OD_REQUEST_H
#define OD_REQUEST_H

#include "common.h"

const char *od_status_label(ODRequestStatus status);
int od_find_index_by_id(const AppState *state, int req_id);

/*
 * Return codes for od_submit_request:
 *  1  = created
 *  0  = duplicate pending/approved OD request for same student/subject/date/session
 * -1  = student or subject not found
 * -2  = student not enrolled in subject
 * -3  = invalid date, session, or empty reason
 * -4  = attendance already marked On-Duty for this session
 * -5  = allocation/storage error
 */
int od_submit_request(AppState *state, const char *student_id, const char *subject_code,
                      const char *date, int session_no, const char *reason, int *out_id);

/*
 * Return codes for od_review_request:
 *  1 = reviewed (and attendance updated if approved)
 *  0 = request not found
 * -1 = request is not in PENDING state
 * -2 = storage/attendance update error
 */
int od_review_request(AppState *state, int req_id, ODRequestStatus decision,
                      const char *reviewer_name, const char *review_note);

int od_cancel_request(AppState *state, int req_id);

#endif /* OD_REQUEST_H */

import { useEffect, useState } from 'react';
import { Check, FileCheck2, X } from 'lucide-react';
import { Card, EmptyState, LoadingState, Modal } from '../components/ui';
import { api } from '../lib/api';
import type { ODRequest, ODRequestStatus } from '../types';

export function OdRequestsPage({
  onRefreshDashboard,
  notify,
}: {
  onRefreshDashboard: () => void;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [requests, setRequests] = useState<ODRequest[]>([]);
  const [loading, setLoading] = useState(true);
  const [filter, setFilter] = useState<'ALL' | ODRequestStatus>('ALL');

  const [reviewTarget, setReviewTarget] = useState<{
    req: ODRequest;
    action: 'APPROVE' | 'REJECT';
  } | null>(null);
  const [reviewNote, setReviewNote] = useState('');
  const [submitting, setSubmitting] = useState(false);

  const loadRequests = async () => {
    setLoading(true);
    try {
      const list = await api.getOdRequests(filter === 'ALL' ? undefined : { status: filter });
      setRequests(list);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to load OD requests.');
    } finally {
      setLoading(false);
    }
  };

  useEffect(() => {
    loadRequests();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [filter]);

  const handleReviewSubmit = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!reviewTarget) return;
    setSubmitting(true);
    try {
      const res = await api.reviewOdRequest(
        reviewTarget.req.id,
        reviewTarget.action,
        reviewNote.trim() || undefined
      );
      notify('success', res.message);
      setReviewTarget(null);
      setReviewNote('');
      loadRequests();
      onRefreshDashboard();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Review failed.');
    } finally {
      setSubmitting(false);
    }
  };

  const statusBadge = (status: ODRequestStatus) => {
    const cls =
      status === 'APPROVED'
        ? 'bg-emerald-50 text-emerald-700 border-emerald-200'
        : status === 'REJECTED'
        ? 'bg-rose-50 text-rose-700 border-rose-200'
        : 'bg-amber-50 text-amber-700 border-amber-200';
    return (
      <span className={`inline-flex px-2 py-0.5 text-xs font-medium rounded border ${cls}`}>
        {status}
      </span>
    );
  };

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <p className="text-sm text-slate-500">
          Review student On-Duty requests. Approving automatically updates attendance to On-Duty.
        </p>
        <div className="flex items-center gap-1.5">
          {(['ALL', 'PENDING', 'APPROVED', 'REJECTED'] as const).map((s) => (
            <button
              key={s}
              onClick={() => setFilter(s)}
              className={`px-3 py-1.5 text-xs font-medium rounded-md border ${
                filter === s
                  ? 'bg-indigo-600 text-white border-indigo-600'
                  : 'bg-white text-slate-700 border-slate-300 hover:bg-slate-50'
              }`}
            >
              {s}
            </button>
          ))}
        </div>
      </div>

      <Card>
        {loading ? (
          <LoadingState />
        ) : requests.length === 0 ? (
          <EmptyState
            icon={<FileCheck2 className="w-5 h-5" />}
            title="No On-Duty requests"
            description="Student OD applications will appear here for review."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">ID</th>
                  <th className="px-4 py-3 font-medium">Student</th>
                  <th className="px-4 py-3 font-medium">Subject</th>
                  <th className="px-4 py-3 font-medium">Date / Session</th>
                  <th className="px-4 py-3 font-medium">Reason</th>
                  <th className="px-4 py-3 font-medium">Status</th>
                  <th className="px-4 py-3 font-medium text-right">Actions</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {requests.map((r) => (
                  <tr key={r.id} className="hover:bg-slate-50/70">
                    <td className="px-4 py-3 text-xs text-slate-400">#{r.id}</td>
                    <td className="px-4 py-3">
                      <div className="font-medium text-slate-900">{r.studentName}</div>
                      <div className="text-xs font-mono text-slate-500">
                        {r.studentId} &middot; {r.department}
                      </div>
                    </td>
                    <td className="px-4 py-3">
                      <div className="font-medium text-slate-900">{r.subjectCode}</div>
                      <div className="text-xs text-slate-500 truncate max-w-[160px]">
                        {r.subjectName}
                      </div>
                    </td>
                    <td className="px-4 py-3 font-mono text-xs text-slate-700">
                      {r.date} &middot; S{r.sessionNo}
                    </td>
                    <td className="px-4 py-3 text-xs text-slate-700 max-w-xs">
                      <div>{r.reason}</div>
                      {r.reviewNote && (
                        <div className="text-slate-400 mt-0.5">Note: {r.reviewNote}</div>
                      )}
                    </td>
                    <td className="px-4 py-3">{statusBadge(r.status)}</td>
                    <td className="px-4 py-3 text-right">
                      {r.status === 'PENDING' ? (
                        <div className="inline-flex items-center gap-1.5">
                          <button
                            onClick={() => {
                              setReviewNote('');
                              setReviewTarget({ req: r, action: 'APPROVE' });
                            }}
                            className="inline-flex items-center gap-1 px-2.5 py-1 text-xs font-medium bg-emerald-600 text-white rounded hover:bg-emerald-700"
                          >
                            <Check className="w-3.5 h-3.5" />
                            Approve
                          </button>
                          <button
                            onClick={() => {
                              setReviewNote('');
                              setReviewTarget({ req: r, action: 'REJECT' });
                            }}
                            className="inline-flex items-center gap-1 px-2.5 py-1 text-xs font-medium bg-rose-600 text-white rounded hover:bg-rose-700"
                          >
                            <X className="w-3.5 h-3.5" />
                            Reject
                          </button>
                        </div>
                      ) : (
                        <span className="text-xs text-slate-400">
                          By {r.reviewedBy || 'Admin'}
                        </span>
                      )}
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>

      <Modal
        open={!!reviewTarget}
        onClose={() => setReviewTarget(null)}
        title={
          reviewTarget
            ? `${reviewTarget.action === 'APPROVE' ? 'Approve' : 'Reject'} OD Request #${
                reviewTarget.req.id
              }`
            : ''
        }
        maxWidth="max-w-md"
      >
        {reviewTarget && (
          <form onSubmit={handleReviewSubmit} className="space-y-4">
            <div className="text-sm text-slate-600 space-y-1 bg-slate-50 p-3 rounded-md border border-slate-200">
              <div>
                <span className="font-semibold text-slate-900">
                  {reviewTarget.req.studentName}
                </span>{' '}
                ({reviewTarget.req.studentId})
              </div>
              <div>
                {reviewTarget.req.subjectCode} &middot; {reviewTarget.req.date} (Session{' '}
                {reviewTarget.req.sessionNo})
              </div>
              <div className="text-xs text-slate-500">Reason: {reviewTarget.req.reason}</div>
            </div>

            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">
                Review Remark (optional)
              </label>
              <input
                value={reviewNote}
                onChange={(e) => setReviewNote(e.target.value)}
                placeholder="e.g., Approved with event certificate"
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>

            <div className="flex justify-end gap-2">
              <button
                type="button"
                onClick={() => setReviewTarget(null)}
                className="px-3.5 py-2 text-sm font-medium text-slate-700 border border-slate-300 rounded-md hover:bg-slate-50"
              >
                Cancel
              </button>
              <button
                type="submit"
                disabled={submitting}
                className={`px-4 py-2 text-sm font-medium text-white rounded-md disabled:opacity-50 ${
                  reviewTarget.action === 'APPROVE'
                    ? 'bg-emerald-600 hover:bg-emerald-700'
                    : 'bg-rose-600 hover:bg-rose-700'
                }`}
              >
                {submitting
                  ? 'Processing...'
                  : reviewTarget.action === 'APPROVE'
                  ? 'Confirm Approval'
                  : 'Confirm Rejection'}
              </button>
            </div>
          </form>
        )}
      </Modal>
    </div>
  );
}

import React, { useEffect, useState } from 'react';
import { BookOpen, Calculator, CalendarCheck, CheckCircle2, Download, FileCheck2, Plus, Send, ShieldCheck, Trash2 } from 'lucide-react';
import { Card, EmptyState, LoadingState, PctBar, RiskBadge } from '../components/ui';
import { api } from '../lib/api';
import type {
  AttendanceRecord,
  AuthUser,
  EligibilityRecord,
  ODRequest,
  RecoverySimulationResponse,
  Student,
  Subject,
} from '../types';

export function StudentPortalPage({
  user,
  notify,
}: {
  user: AuthUser;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [student, setStudent] = useState<Student | null>(null);
  const [subjects, setSubjects] = useState<Subject[]>([]);
  const [eligibility, setEligibility] = useState<EligibilityRecord[]>([]);
  const [attendance, setAttendance] = useState<AttendanceRecord[]>([]);
  const [odRequests, setOdRequests] = useState<ODRequest[]>([]);
  const [busyCourse, setBusyCourse] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);

  const [odSubject, setOdSubject] = useState('');
  const [odDate, setOdDate] = useState(() => new Date().toISOString().slice(0, 10));
  const [odSession, setOdSession] = useState(1);
  const [odReason, setOdReason] = useState('');
  const [odSubmitting, setOdSubmitting] = useState(false);

  const [simSubject, setSimSubject] = useState('');
  const [futureAttend, setFutureAttend] = useState(5);
  const [futureMiss, setFutureMiss] = useState(0);
  const [simResult, setSimResult] = useState<RecoverySimulationResponse | null>(null);

  const loadPortalData = () => {
    setLoading(true);
    Promise.all([
      api.getStudents(),
      api.getSubjects(),
      api.getEligibility({ studentId: user.studentId }),
      api.getAttendance({ studentId: user.studentId }),
      api.getOdRequests({ studentId: user.studentId }),
    ])
      .then(([stList, subList, eligList, attList, odList]) => {
        setStudent(stList[0] || null);
        setSubjects(subList);
        setEligibility(eligList);
        setAttendance(attList);
        setOdRequests(odList);
        if (eligList.length > 0) {
          setSimSubject((prev) => prev || eligList[0].subjectCode);
          setOdSubject((prev) => prev || eligList[0].subjectCode);
        }
      })
      .catch((err) => notify('error', err instanceof Error ? err.message : 'Failed to load data.'))
      .finally(() => setLoading(false));
  };

  useEffect(() => {
    loadPortalData();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [user.studentId]);

  const handleSubmitOd = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!odSubject) return;
    setOdSubmitting(true);
    try {
      const res = await api.submitOdRequest({
        subjectCode: odSubject,
        date: odDate,
        sessionNo: Number(odSession),
        reason: odReason,
      });
      notify('success', res.message);
      setOdReason('');
      loadPortalData();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to submit OD request.');
    } finally {
      setOdSubmitting(false);
    }
  };

  const handleCancelOd = async (id: number) => {
    try {
      await api.cancelOdRequest(id);
      notify('success', 'OD request cancelled.');
      loadPortalData();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to cancel OD request.');
    }
  };

  const handleSelectCourse = async (code: string) => {
    setBusyCourse(code);
    try {
      const res = await api.studentSelectCourse(user.studentId, code);
      notify('success', res.message);
      loadPortalData();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Course selection failed.');
    } finally {
      setBusyCourse(null);
    }
  };

  const handleDropCourse = async (code: string) => {
    setBusyCourse(code);
    try {
      const res = await api.studentDropCourse(user.studentId, code);
      notify('info', res.message);
      loadPortalData();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to drop course.');
    } finally {
      setBusyCourse(null);
    }
  };

  const handleSimulate = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!simSubject) return;
    try {
      const res = await api.simulateRecovery({
        studentId: user.studentId,
        subjectCode: simSubject,
        futureAttend: Number(futureAttend),
        futureMiss: Number(futureMiss),
      });
      setSimResult(res);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Simulation failed.');
    }
  };

  if (loading) return <LoadingState />;

  return (
    <div className="space-y-6">
      {student && (
        <div className="grid grid-cols-1 sm:grid-cols-3 gap-4">
          <Card className="p-4">
            <div className="text-xs font-medium uppercase text-slate-500">Student Profile</div>
            <div className="mt-1.5 text-base font-semibold text-slate-900">{student.name}</div>
            <div className="text-xs text-slate-500 mt-0.5">
              {student.id} &middot; {student.department} &middot; Y{student.year} Sem{' '}
              {student.semester} Sec {student.section}
            </div>
          </Card>
          <Card className="p-4">
            <div className="text-xs font-medium uppercase text-slate-500">Overall Attendance</div>
            <div className="mt-1.5 text-2xl font-bold text-slate-900">
              {student.hasData ? `${student.overallPct.toFixed(2)}%` : 'N/A'}
            </div>
            <div className="text-xs text-slate-500 mt-0.5">
              {student.attended} attended / {student.conducted} conducted
            </div>
          </Card>
          <Card className="p-4 flex items-center justify-between">
            <div>
              <div className="text-xs font-medium uppercase text-slate-500">Overall Status</div>
              <div className="mt-2">
                <RiskBadge level={student.riskLevel} />
              </div>
            </div>
            <button
              type="button"
              onClick={() => api.downloadCsvReport('eligibility', student.id)}
              className="inline-flex items-center gap-1.5 px-3 py-2 text-xs font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
            >
              <Download className="w-3.5 h-3.5" />
              Export CSV
            </button>
          </Card>
        </div>
      )}

      {student && (
        <Card>
          <div className="px-5 py-3.5 border-b border-slate-200 flex items-center justify-between">
            <div className="flex items-center gap-2">
              <BookOpen className="w-4 h-4 text-indigo-600" />
              <h3 className="text-sm font-semibold text-slate-900">
                Course Selection (Floated Subjects for Sem {student.semester})
              </h3>
            </div>
            <span className="text-xs text-slate-500">
              Atomic seat-locked enrollment
            </span>
          </div>
          {(() => {
            const floated = subjects.filter(
              (s) => s.isFloated && s.semester === student.semester
            );
            const enrolledCodes = new Set(eligibility.map((e) => e.subjectCode));
            if (floated.length === 0) {
              return (
                <EmptyState
                  icon={<BookOpen className="w-5 h-5" />}
                  title="No floated courses available"
                  description={`No subjects are currently floated for Semester ${student.semester}. Ask your Admin/Faculty to create and float subjects.`}
                />
              );
            }
            return (
              <div className="overflow-x-auto">
                <table className="w-full text-sm text-left">
                  <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                    <tr>
                      <th className="px-4 py-2.5 font-medium">Code</th>
                      <th className="px-4 py-2.5 font-medium">Subject Name</th>
                      <th className="px-4 py-2.5 font-medium">Faculty</th>
                      <th className="px-4 py-2.5 font-medium text-right">Planned</th>
                      <th className="px-4 py-2.5 font-medium text-right">Seats</th>
                      <th className="px-4 py-2.5 font-medium text-right">Action</th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-slate-100">
                    {floated.map((sub) => {
                      const isEnrolled = enrolledCodes.has(sub.code);
                      const isFull = sub.enrolledCount >= (sub.maxSeats ?? 60);
                      const isBusy = busyCourse === sub.code;
                      return (
                        <tr key={sub.code}>
                          <td className="px-4 py-2.5 font-mono text-xs font-semibold text-slate-900">
                            {sub.code}
                          </td>
                          <td className="px-4 py-2.5 font-medium text-slate-900">{sub.name}</td>
                          <td className="px-4 py-2.5 text-slate-600">{sub.faculty}</td>
                          <td className="px-4 py-2.5 text-right text-slate-600">
                            {sub.totalPlannedClasses}
                          </td>
                          <td className="px-4 py-2.5 text-right text-slate-700">
                            {sub.enrolledCount} / {sub.maxSeats ?? 60}
                          </td>
                          <td className="px-4 py-2.5 text-right">
                            {isEnrolled ? (
                              <button
                                type="button"
                                disabled={isBusy}
                                onClick={() => handleDropCourse(sub.code)}
                                className="px-2.5 py-1 text-xs font-medium text-rose-700 bg-rose-50 hover:bg-rose-100 border border-rose-200 rounded disabled:opacity-50"
                              >
                                {isBusy ? 'Updating...' : 'Drop Course'}
                              </button>
                            ) : (
                              <button
                                type="button"
                                disabled={isBusy || isFull}
                                onClick={() => handleSelectCourse(sub.code)}
                                className="inline-flex items-center gap-1 px-2.5 py-1 text-xs font-medium bg-indigo-600 text-white rounded hover:bg-indigo-700 disabled:opacity-50"
                              >
                                <Plus className="w-3.5 h-3.5" />
                                {isBusy ? 'Enrolling...' : isFull ? 'Full' : 'Select Course'}
                              </button>
                            )}
                          </td>
                        </tr>
                      );
                    })}
                  </tbody>
                </table>
              </div>
            );
          })()}
        </Card>
      )}

      <Card>
        <div className="px-5 py-3.5 border-b border-slate-200 flex items-center gap-2">
          <ShieldCheck className="w-4 h-4 text-indigo-600" />
          <h3 className="text-sm font-semibold text-slate-900">My Subject-Wise Eligibility</h3>
        </div>
        {eligibility.length === 0 ? (
          <EmptyState
            icon={<ShieldCheck className="w-5 h-5" />}
            title="No subjects enrolled yet"
            description="Once your faculty assigns subjects and marks attendance, your eligibility will appear here."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">Subject</th>
                  <th className="px-4 py-3 font-medium text-right">Att / Cond</th>
                  <th className="px-4 py-3 font-medium text-right">Remaining</th>
                  <th className="px-4 py-3 font-medium text-right">Current %</th>
                  <th className="px-4 py-3 font-medium text-right">Max %</th>
                  <th className="px-4 py-3 font-medium">Status</th>
                  <th className="px-4 py-3 font-medium">Guidance</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {eligibility.map((r) => (
                  <tr key={r.subjectCode}>
                    <td className="px-4 py-3">
                      <div className="font-medium text-slate-900">{r.subjectCode}</div>
                      <div className="text-xs text-slate-500">{r.subjectName}</div>
                    </td>
                    <td className="px-4 py-3 text-right">
                      {r.attended} / {r.conducted}
                    </td>
                    <td className="px-4 py-3 text-right">{r.remaining}</td>
                    <td className="px-4 py-3 text-right">
                      <div className="flex flex-col items-end gap-1">
                        <span className="font-semibold text-slate-900 tabular-nums">
                          {r.hasData ? `${r.currentPct.toFixed(2)}%` : 'N/A'}
                        </span>
                        {r.hasData && <PctBar pct={r.currentPct} />}
                      </div>
                    </td>
                    <td className="px-4 py-3 text-right text-slate-600">
                      {r.maxPossiblePct.toFixed(1)}%
                    </td>
                    <td className="px-4 py-3">
                      <RiskBadge level={r.riskLevel} />
                    </td>
                    <td className="px-4 py-3 text-xs text-slate-600">{r.explanation}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>

      {eligibility.length > 0 && (
        <Card className="p-5">
          <div className="flex items-center gap-2 mb-4">
            <FileCheck2 className="w-4 h-4 text-indigo-600" />
            <h3 className="text-sm font-semibold text-slate-900">Apply for On-Duty (OD)</h3>
          </div>
          <form onSubmit={handleSubmitOd} className="grid grid-cols-1 sm:grid-cols-5 gap-3 items-end">
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Subject</label>
              <select
                value={odSubject}
                onChange={(e) => setOdSubject(e.target.value)}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              >
                {eligibility.map((e) => (
                  <option key={e.subjectCode} value={e.subjectCode}>
                    {e.subjectCode} - {e.subjectName}
                  </option>
                ))}
              </select>
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Date</label>
              <input
                type="date"
                required
                value={odDate}
                onChange={(e) => setOdDate(e.target.value)}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Session #</label>
              <input
                type="number"
                min={1}
                max={10}
                required
                value={odSession}
                onChange={(e) => setOdSession(Number(e.target.value))}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Reason / Event</label>
              <input
                required
                value={odReason}
                onChange={(e) => setOdReason(e.target.value)}
                placeholder="e.g., Hackathon / Symposium"
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <button
              type="submit"
              disabled={odSubmitting}
              className="inline-flex items-center justify-center gap-1.5 px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700 disabled:opacity-50"
            >
              <Send className="w-3.5 h-3.5" />
              {odSubmitting ? 'Submitting...' : 'Request OD'}
            </button>
          </form>

          {odRequests.length > 0 && (
            <div className="mt-5 pt-4 border-t border-slate-200 overflow-x-auto">
              <table className="w-full text-sm text-left">
                <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                  <tr>
                    <th className="px-3 py-2 font-medium">Subject</th>
                    <th className="px-3 py-2 font-medium">Date / Session</th>
                    <th className="px-3 py-2 font-medium">Reason</th>
                    <th className="px-3 py-2 font-medium">Status</th>
                    <th className="px-3 py-2 font-medium">Faculty Remark</th>
                    <th className="px-3 py-2 font-medium text-right">Action</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-slate-100">
                  {odRequests.map((r) => (
                    <tr key={r.id}>
                      <td className="px-3 py-2 font-medium">{r.subjectCode}</td>
                      <td className="px-3 py-2 font-mono text-xs">
                        {r.date} &middot; S{r.sessionNo}
                      </td>
                      <td className="px-3 py-2 text-xs text-slate-700">{r.reason}</td>
                      <td className="px-3 py-2">
                        <span
                          className={`px-2 py-0.5 text-xs font-medium rounded border ${r.status === 'APPROVED'
                            ? 'bg-emerald-50 text-emerald-700 border-emerald-200'
                            : r.status === 'REJECTED'
                              ? 'bg-rose-50 text-rose-700 border-rose-200'
                              : 'bg-amber-50 text-amber-700 border-amber-200'
                            }`}
                        >
                          {r.status}
                        </span>
                      </td>
                      <td className="px-3 py-2 text-xs text-slate-500">
                        {r.reviewNote || (r.reviewedBy ? `Reviewed by ${r.reviewedBy}` : '—')}
                      </td>
                      <td className="px-3 py-2 text-right">
                        {r.status === 'PENDING' && (
                          <button
                            onClick={() => handleCancelOd(r.id)}
                            className="p-1 text-slate-400 hover:text-rose-600"
                            title="Cancel pending request"
                          >
                            <Trash2 className="w-4 h-4" />
                          </button>
                        )}
                      </td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          )}
        </Card>
      )}

      {eligibility.length > 0 && (
        <Card className="p-5">
          <div className="flex items-center gap-2 mb-4">
            <Calculator className="w-4 h-4 text-indigo-600" />
            <h3 className="text-sm font-semibold text-slate-900">Recovery Simulator</h3>
          </div>
          <form onSubmit={handleSimulate} className="grid grid-cols-1 sm:grid-cols-4 gap-3 items-end">
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Subject</label>
              <select
                value={simSubject}
                onChange={(e) => setSimSubject(e.target.value)}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              >
                {eligibility.map((e) => (
                  <option key={e.subjectCode} value={e.subjectCode}>
                    {e.subjectCode} - {e.subjectName}
                  </option>
                ))}
              </select>
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Future Attend</label>
              <input
                type="number"
                min={0}
                max={300}
                value={futureAttend}
                onChange={(e) => setFutureAttend(Number(e.target.value))}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Future Miss</label>
              <input
                type="number"
                min={0}
                max={300}
                value={futureMiss}
                onChange={(e) => setFutureMiss(Number(e.target.value))}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <button
              type="submit"
              className="px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
            >
              Simulate
            </button>
          </form>

          {simResult && (
            <div className="mt-4 p-4 rounded-md bg-slate-50 border border-slate-200 flex flex-wrap items-center justify-between gap-4 text-sm">
              <div>
                Projected: <span className="font-semibold">{simResult.simulation.projectedAttended}/{simResult.simulation.projectedConducted}</span>{' '}
                = <span className="font-bold text-indigo-600">{simResult.simulation.projectedPct.toFixed(2)}%</span>
              </div>
              <span
                className={`inline-flex items-center gap-1 text-xs font-semibold ${simResult.simulation.isEligible ? 'text-emerald-700' : 'text-rose-600'
                  }`}
              >
                <CheckCircle2 className="w-4 h-4" />
                {simResult.simulation.isEligible ? 'ELIGIBLE' : 'BELOW THRESHOLD'}
              </span>
            </div>
          )}
        </Card>
      )}

      <Card>
        <div className="px-5 py-3.5 border-b border-slate-200 flex items-center gap-2">
          <CalendarCheck className="w-4 h-4 text-indigo-600" />
          <h3 className="text-sm font-semibold text-slate-900">My Attendance History</h3>
        </div>
        {attendance.length === 0 ? (
          <EmptyState
            icon={<CalendarCheck className="w-5 h-5" />}
            title="No attendance records yet"
            description="Your session-by-session attendance records will appear here."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-2.5 font-medium">Date</th>
                  <th className="px-4 py-2.5 font-medium">Session</th>
                  <th className="px-4 py-2.5 font-medium">Subject</th>
                  <th className="px-4 py-2.5 font-medium">Status</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {attendance.slice(0, 50).map((r) => (
                  <tr key={r.id}>
                    <td className="px-4 py-2.5 font-mono text-xs">{r.date}</td>
                    <td className="px-4 py-2.5">S{r.sessionNo}</td>
                    <td className="px-4 py-2.5 font-medium">{r.subjectCode} - {r.subjectName}</td>
                    <td className="px-4 py-2.5">
                      <span
                        className={`px-2 py-0.5 text-xs font-medium rounded ${r.status === 0
                          ? 'bg-emerald-50 text-emerald-700'
                          : r.status === 1
                            ? 'bg-rose-50 text-rose-700'
                            : 'bg-indigo-50 text-indigo-700'
                          }`}
                      >
                        {r.statusLabel}
                      </span>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>
    </div>
  );
}

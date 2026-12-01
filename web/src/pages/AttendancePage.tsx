import React, { useEffect, useState } from 'react';
import { CalendarCheck, Plus, Trash2 } from 'lucide-react';
import { Card, EmptyState, LoadingState, Modal } from '../components/ui';
import { api } from '../lib/api';
import type { AttendanceRecord, EnrolledStudent, Student, Subject } from '../types';

export function AttendancePage({
  subjects,
  students,
  onRefreshDashboard,
  notify,
}: {
  subjects: Subject[];
  students: Student[];
  onRefreshDashboard: () => void;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [records, setRecords] = useState<AttendanceRecord[]>([]);
  const [loading, setLoading] = useState(true);
  const [filterStudent, setFilterStudent] = useState('');
  const [filterSubject, setFilterSubject] = useState('');
  const [filterDate, setFilterDate] = useState('');

  const [markOpen, setMarkOpen] = useState(false);
  const [sessionSubject, setSessionSubject] = useState('');
  const [sessionDate, setSessionDate] = useState(() => new Date().toISOString().slice(0, 10));
  const [sessionNo, setSessionNo] = useState(1);
  const [enrolled, setEnrolled] = useState<EnrolledStudent[]>([]);
  const [statuses, setStatuses] = useState<Record<string, 0 | 1 | 2>>({});
  const [submitting, setSubmitting] = useState(false);

  const loadRecords = async () => {
    setLoading(true);
    try {
      const data = await api.getAttendance({
        studentId: filterStudent || undefined,
        subjectCode: filterSubject || undefined,
        date: filterDate || undefined,
      });
      setRecords(data);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to load attendance.');
    } finally {
      setLoading(false);
    }
  };

  useEffect(() => {
    loadRecords();
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [filterStudent, filterSubject, filterDate]);

  const openMarkSession = async () => {
    const code = subjects[0]?.code || '';
    setSessionSubject(code);
    setMarkOpen(true);
    if (code) await loadEnrolledForSession(code);
  };

  const loadEnrolledForSession = async (code: string) => {
    if (!code) {
      setEnrolled([]);
      return;
    }
    try {
      const list = await api.getSubjectEnrollments(code);
      setEnrolled(list);
      const initial: Record<string, 0 | 1 | 2> = {};
      list.forEach((s) => {
        initial[s.studentId] = 0;
      });
      setStatuses(initial);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to load enrolled students.');
    }
  };

  const handleMarkSubmit = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!sessionSubject || enrolled.length === 0) return;
    setSubmitting(true);
    try {
      const res = await api.markAttendanceBatch({
        subjectCode: sessionSubject,
        date: sessionDate,
        sessionNo: Number(sessionNo),
        records: enrolled.map((s) => ({
          studentId: s.studentId,
          status: statuses[s.studentId] ?? 0,
        })),
      });
      notify(
        'success',
        `Saved session: ${res.recorded} recorded, ${res.duplicates} duplicate(s) skipped.`
      );
      setMarkOpen(false);
      loadRecords();
      onRefreshDashboard();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to save session.');
    } finally {
      setSubmitting(false);
    }
  };

  const handleStatusChange = async (id: number, newStatus: 0 | 1 | 2) => {
    try {
      await api.updateAttendance(id, newStatus);
      notify('success', `Updated record #${id}.`);
      loadRecords();
      onRefreshDashboard();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to update record.');
    }
  };

  const handleDelete = async (id: number) => {
    try {
      await api.deleteAttendance(id);
      notify('success', `Deleted attendance record #${id}.`);
      loadRecords();
      onRefreshDashboard();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to delete record.');
    }
  };

  return (
    <div className="space-y-4">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div className="flex flex-wrap items-center gap-2.5">
          <select
            value={filterSubject}
            onChange={(e) => setFilterSubject(e.target.value)}
            className="px-3 py-2 text-sm bg-white border border-slate-300 rounded-md"
          >
            <option value="">All Subjects</option>
            {subjects.map((s) => (
              <option key={s.code} value={s.code}>
                {s.code} - {s.name}
              </option>
            ))}
          </select>
          <select
            value={filterStudent}
            onChange={(e) => setFilterStudent(e.target.value)}
            className="px-3 py-2 text-sm bg-white border border-slate-300 rounded-md"
          >
            <option value="">All Students</option>
            {students.map((s) => (
              <option key={s.id} value={s.id}>
                {s.id} - {s.name}
              </option>
            ))}
          </select>
          <input
            type="date"
            value={filterDate}
            onChange={(e) => setFilterDate(e.target.value)}
            className="px-3 py-2 text-sm bg-white border border-slate-300 rounded-md"
          />
          {(filterDate || filterStudent || filterSubject) && (
            <button
              onClick={() => {
                setFilterDate('');
                setFilterStudent('');
                setFilterSubject('');
              }}
              className="text-xs text-slate-600 hover:text-slate-900 underline"
            >
              Clear filters
            </button>
          )}
        </div>
        <button
          onClick={openMarkSession}
          disabled={subjects.length === 0}
          className="inline-flex items-center gap-1.5 px-3.5 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700 disabled:opacity-50"
        >
          <Plus className="w-4 h-4" />
          Mark Session Attendance
        </button>
      </div>

      <Card>
        {loading ? (
          <LoadingState />
        ) : records.length === 0 ? (
          <EmptyState
            icon={<CalendarCheck className="w-5 h-5" />}
            title="No attendance records match"
            description="Mark a session or adjust your filters."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">ID</th>
                  <th className="px-4 py-3 font-medium">Date</th>
                  <th className="px-4 py-3 font-medium">Session</th>
                  <th className="px-4 py-3 font-medium">Subject</th>
                  <th className="px-4 py-3 font-medium">Student</th>
                  <th className="px-4 py-3 font-medium">Status</th>
                  <th className="px-4 py-3 font-medium text-right">Actions</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {records.slice(0, 150).map((r) => (
                  <tr key={r.id} className="hover:bg-slate-50/70">
                    <td className="px-4 py-2.5 text-xs text-slate-400">#{r.id}</td>
                    <td className="px-4 py-2.5 text-slate-700 font-mono text-xs">{r.date}</td>
                    <td className="px-4 py-2.5 text-slate-600">S{r.sessionNo}</td>
                    <td className="px-4 py-2.5 font-medium text-slate-900">{r.subjectCode}</td>
                    <td className="px-4 py-2.5 text-slate-800">
                      <span className="font-mono text-xs text-slate-500 mr-1.5">{r.studentId}</span>
                      {r.studentName}
                    </td>
                    <td className="px-4 py-2.5">
                      <select
                        value={r.status}
                        onChange={(e) => handleStatusChange(r.id, Number(e.target.value) as 0 | 1 | 2)}
                        className={`px-2 py-1 text-xs font-medium rounded border ${
                          r.status === 0
                            ? 'bg-emerald-50 text-emerald-700 border-emerald-200'
                            : r.status === 1
                            ? 'bg-rose-50 text-rose-700 border-rose-200'
                            : 'bg-indigo-50 text-indigo-700 border-indigo-200'
                        }`}
                      >
                        <option value={0}>Present</option>
                        <option value={1}>Absent</option>
                        <option value={2}>On-Duty</option>
                      </select>
                    </td>
                    <td className="px-4 py-2.5 text-right">
                      <button
                        onClick={() => handleDelete(r.id)}
                        className="p-1 text-slate-400 hover:text-rose-600 rounded hover:bg-rose-50"
                        title="Delete record"
                      >
                        <Trash2 className="w-4 h-4" />
                      </button>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>

      <Modal
        open={markOpen}
        onClose={() => setMarkOpen(false)}
        title="Mark Session Attendance"
        maxWidth="max-w-2xl"
      >
        <form onSubmit={handleMarkSubmit} className="space-y-4">
          <div className="grid grid-cols-1 sm:grid-cols-3 gap-3">
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Subject</label>
              <select
                value={sessionSubject}
                onChange={(e) => {
                  setSessionSubject(e.target.value);
                  loadEnrolledForSession(e.target.value);
                }}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              >
                {subjects.map((s) => (
                  <option key={s.code} value={s.code}>
                    {s.code} - {s.name}
                  </option>
                ))}
              </select>
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Date</label>
              <input
                type="date"
                required
                value={sessionDate}
                onChange={(e) => setSessionDate(e.target.value)}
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
                value={sessionNo}
                onChange={(e) => setSessionNo(Number(e.target.value))}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
          </div>

          {enrolled.length === 0 ? (
            <p className="text-sm text-amber-700 bg-amber-50 border border-amber-200 rounded-md p-3">
              No students are enrolled in this subject. Assign students in the Subjects page first.
            </p>
          ) : (
            <div className="border border-slate-200 rounded-md divide-y divide-slate-100 max-h-72 overflow-y-auto">
              {enrolled.map((st) => (
                <div key={st.studentId} className="px-3.5 py-2.5 flex items-center justify-between">
                  <div className="text-sm">
                    <span className="font-mono text-xs font-semibold text-slate-900 mr-2">
                      {st.studentId}
                    </span>
                    <span className="text-slate-800">{st.studentName}</span>
                  </div>
                  <div className="flex gap-1.5">
                    {(
                      [
                        { v: 0, label: 'Present', active: 'bg-emerald-600 text-white border-emerald-600' },
                        { v: 1, label: 'Absent', active: 'bg-rose-600 text-white border-rose-600' },
                        { v: 2, label: 'On-Duty', active: 'bg-indigo-600 text-white border-indigo-600' },
                      ] as const
                    ).map((opt) => (
                      <button
                        key={opt.v}
                        type="button"
                        onClick={() => setStatuses({ ...statuses, [st.studentId]: opt.v })}
                        className={`px-2.5 py-1 text-xs font-medium rounded border ${
                          (statuses[st.studentId] ?? 0) === opt.v
                            ? opt.active
                            : 'bg-white text-slate-600 border-slate-300 hover:bg-slate-50'
                        }`}
                      >
                        {opt.label}
                      </button>
                    ))}
                  </div>
                </div>
              ))}
            </div>
          )}

          <div className="flex justify-end gap-2 pt-2">
            <button
              type="button"
              onClick={() => setMarkOpen(false)}
              className="px-3.5 py-2 text-sm font-medium text-slate-700 border border-slate-300 rounded-md hover:bg-slate-50"
            >
              Cancel
            </button>
            <button
              type="submit"
              disabled={submitting || enrolled.length === 0}
              className="px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700 disabled:opacity-50"
            >
              {submitting ? 'Saving...' : 'Save Session Attendance'}
            </button>
          </div>
        </form>
      </Modal>
    </div>
  );
}

import React, { useEffect, useState } from 'react';
import { Calculator, CheckCircle2, Download, ShieldCheck } from 'lucide-react';
import { Card, EmptyState, LoadingState, PctBar, RiskBadge } from '../components/ui';
import { api } from '../lib/api';
import type { EligibilityRecord, RecoverySimulationResponse, Student, Subject } from '../types';

export function EligibilityPage({
  students,
  subjects,
  notify,
}: {
  students: Student[];
  subjects: Subject[];
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [records, setRecords] = useState<EligibilityRecord[]>([]);
  const [loading, setLoading] = useState(true);
  const [filterStudent, setFilterStudent] = useState('');
  const [filterSubject, setFilterSubject] = useState('');

  const [simStudent, setSimStudent] = useState('');
  const [simSubject, setSimSubject] = useState('');
  const [futureAttend, setFutureAttend] = useState(5);
  const [futureMiss, setFutureMiss] = useState(0);
  const [simResult, setSimResult] = useState<RecoverySimulationResponse | null>(null);
  const [simLoading, setSimLoading] = useState(false);

  useEffect(() => {
    setLoading(true);
    api
      .getEligibility({
        studentId: filterStudent || undefined,
        subjectCode: filterSubject || undefined,
      })
      .then(setRecords)
      .catch((err) => notify('error', err instanceof Error ? err.message : 'Failed to load eligibility.'))
      .finally(() => setLoading(false));
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [filterStudent, filterSubject]);

  useEffect(() => {
    if (!simStudent && students.length > 0) setSimStudent(students[0].id);
    if (!simSubject && subjects.length > 0) setSimSubject(subjects[0].code);
  }, [students, subjects, simStudent, simSubject]);

  const handleSimulate = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!simStudent || !simSubject) return;
    setSimLoading(true);
    try {
      const res = await api.simulateRecovery({
        studentId: simStudent,
        subjectCode: simSubject,
        futureAttend: Number(futureAttend),
        futureMiss: Number(futureMiss),
      });
      setSimResult(res);
    } catch (err) {
      setSimResult(null);
      notify('error', err instanceof Error ? err.message : 'Simulation failed.');
    } finally {
      setSimLoading(false);
    }
  };

  return (
    <div className="space-y-6">
      <div className="flex flex-wrap items-center justify-between gap-3">
        <div className="flex flex-wrap items-center gap-2.5">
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
        </div>
        <button
          type="button"
          onClick={() => api.downloadCsvReport('eligibility', filterStudent || undefined)}
          className="inline-flex items-center gap-1.5 px-3.5 py-2 text-sm font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
        >
          <Download className="w-4 h-4" />
          Export Eligibility CSV
        </button>
      </div>

      <Card>
        {loading ? (
          <LoadingState />
        ) : records.length === 0 ? (
          <EmptyState
            icon={<ShieldCheck className="w-5 h-5" />}
            title="No eligibility records"
            description="Enroll students in subjects and mark attendance to view eligibility."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">Student</th>
                  <th className="px-4 py-3 font-medium">Subject</th>
                  <th className="px-4 py-3 font-medium text-right">Att / Cond</th>
                  <th className="px-4 py-3 font-medium text-right">Rem</th>
                  <th className="px-4 py-3 font-medium text-right">Current %</th>
                  <th className="px-4 py-3 font-medium text-right">Max %</th>
                  <th className="px-4 py-3 font-medium text-right">Need / Skips</th>
                  <th className="px-4 py-3 font-medium">Status</th>
                  <th className="px-4 py-3 font-medium">Explanation</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {records.map((r) => (
                  <tr key={`${r.studentId}-${r.subjectCode}`} className="hover:bg-slate-50/70">
                    <td className="px-4 py-3">
                      <div className="font-medium text-slate-900">{r.studentName}</div>
                      <div className="text-xs font-mono text-slate-500">{r.studentId}</div>
                    </td>
                    <td className="px-4 py-3">
                      <div className="font-medium text-slate-900">{r.subjectCode}</div>
                      <div className="text-xs text-slate-500 truncate max-w-[160px]">{r.subjectName}</div>
                    </td>
                    <td className="px-4 py-3 text-right text-slate-700">
                      {r.attended} / {r.conducted}
                    </td>
                    <td className="px-4 py-3 text-right text-slate-600">{r.remaining}</td>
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
                    <td className="px-4 py-3 text-right text-xs">
                      {r.isEligible ? (
                        <span className="text-emerald-700 font-medium">
                          {r.safeSkipsLeft} skip(s)
                        </span>
                      ) : r.isRecoverable ? (
                        <span className="text-amber-700 font-medium">
                          Need {r.classesNeeded}
                        </span>
                      ) : (
                        <span className="text-rose-600 font-medium">Unrecoverable</span>
                      )}
                    </td>
                    <td className="px-4 py-3">
                      <RiskBadge level={r.riskLevel} />
                    </td>
                    <td className="px-4 py-3 text-xs text-slate-600 max-w-xs">{r.explanation}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>

      <Card className="p-5">
        <div className="flex items-center gap-2 mb-4">
          <Calculator className="w-4 h-4 text-indigo-600" />
          <div>
            <h3 className="text-sm font-semibold text-slate-900">
              Attendance Recovery Calculator & Simulator
            </h3>
            <p className="text-xs text-slate-500">
              Simulate future attendance scenarios using the C recovery engine
            </p>
          </div>
        </div>

        <form onSubmit={handleSimulate} className="grid grid-cols-1 sm:grid-cols-5 gap-3 items-end">
          <div>
            <label className="block text-xs font-medium text-slate-700 mb-1">Student</label>
            <select
              value={simStudent}
              onChange={(e) => setSimStudent(e.target.value)}
              className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
            >
              {students.map((s) => (
                <option key={s.id} value={s.id}>
                  {s.id} - {s.name}
                </option>
              ))}
            </select>
          </div>
          <div>
            <label className="block text-xs font-medium text-slate-700 mb-1">Subject</label>
            <select
              value={simSubject}
              onChange={(e) => setSimSubject(e.target.value)}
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
            disabled={simLoading}
            className="px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700 disabled:opacity-50"
          >
            {simLoading ? 'Calculating...' : 'Run Simulation'}
          </button>
        </form>

        {simResult && (
          <div className="mt-5 grid grid-cols-1 lg:grid-cols-2 gap-4 pt-4 border-t border-slate-200">
            <div className="p-4 rounded-md bg-slate-50 border border-slate-200 space-y-2 text-sm">
              <div className="flex items-center justify-between">
                <span className="font-semibold text-slate-900">Custom Scenario Projection</span>
                <span
                  className={`inline-flex items-center gap-1 text-xs font-semibold ${
                    simResult.simulation.isEligible ? 'text-emerald-700' : 'text-rose-600'
                  }`}
                >
                  <CheckCircle2 className="w-3.5 h-3.5" />
                  {simResult.simulation.isEligible ? 'ELIGIBLE' : 'BELOW THRESHOLD'}
                </span>
              </div>
              <div className="text-slate-600">
                Current: {simResult.current.attended}/{simResult.current.conducted} (
                {simResult.current.currentPct.toFixed(2)}%) &middot; Remaining:{' '}
                {simResult.current.remaining}
              </div>
              <div className="text-slate-900 font-medium">
                Projected: {simResult.simulation.projectedAttended}/
                {simResult.simulation.projectedConducted} ={' '}
                <span className="text-indigo-600 font-bold">
                  {simResult.simulation.projectedPct.toFixed(2)}%
                </span>
              </div>
            </div>

            <div className="space-y-2">
              {simResult.scenarios.map((sc) => (
                <div
                  key={sc.label}
                  className="flex items-center justify-between px-3.5 py-2 rounded-md border border-slate-200 text-xs"
                >
                  <span className="text-slate-700 font-medium">{sc.label}</span>
                  <div className="flex items-center gap-3">
                    <span className="font-semibold text-slate-900">{sc.pct.toFixed(2)}%</span>
                    <span
                      className={`px-2 py-0.5 rounded font-medium ${
                        sc.eligible
                          ? 'bg-emerald-50 text-emerald-700'
                          : 'bg-rose-50 text-rose-700'
                      }`}
                    >
                      {sc.eligible ? 'ELIGIBLE' : 'INELIGIBLE'}
                    </span>
                  </div>
                </div>
              ))}
            </div>
          </div>
        )}
      </Card>
    </div>
  );
}

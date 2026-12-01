import { useEffect, useMemo, useState } from 'react';
import { AlertOctagon, Download } from 'lucide-react';
import { Card, EmptyState, LoadingState, RiskBadge } from '../components/ui';
import { api } from '../lib/api';
import type { EligibilityRecord, RiskLevel } from '../types';

export function RiskPage({
  notify,
}: {
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [records, setRecords] = useState<EligibilityRecord[]>([]);
  const [loading, setLoading] = useState(true);
  const [filter, setFilter] = useState<'ALL' | RiskLevel>('ALL');

  useEffect(() => {
    setLoading(true);
    api
      .getEligibility()
      .then(setRecords)
      .catch((err) => notify('error', err instanceof Error ? err.message : 'Failed to load risk data.'))
      .finally(() => setLoading(false));
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  const counts = useMemo(() => {
    const c = { SAFE: 0, WARNING: 0, CRITICAL: 0, INELIGIBLE: 0 };
    records.forEach((r) => {
      c[r.riskLevel]++;
    });
    return c;
  }, [records]);

  const filtered = useMemo(() => {
    return filter === 'ALL' ? records : records.filter((r) => r.riskLevel === filter);
  }, [records, filter]);

  if (loading) return <LoadingState />;

  return (
    <div className="space-y-5">
      <div className="grid grid-cols-2 lg:grid-cols-4 gap-4">
        {(
          [
            { key: 'SAFE', label: 'Safe', color: 'border-emerald-200 bg-emerald-50/50 text-emerald-800' },
            { key: 'WARNING', label: 'Warning (At Risk)', color: 'border-amber-200 bg-amber-50/50 text-amber-800' },
            { key: 'CRITICAL', label: 'Critical (Recoverable)', color: 'border-orange-200 bg-orange-50/50 text-orange-800' },
            { key: 'INELIGIBLE', label: 'Ineligible', color: 'border-rose-200 bg-rose-50/50 text-rose-800' },
          ] as const
        ).map((item) => (
          <button
            key={item.key}
            onClick={() => setFilter(filter === item.key ? 'ALL' : item.key)}
            className={`text-left p-4 rounded-lg border transition-all ${item.color} ${filter === item.key ? 'ring-2 ring-indigo-500' : ''
              }`}
          >
            <div className="text-xs font-semibold uppercase tracking-wider">{item.label}</div>
            <div className="text-2xl font-bold mt-1">{counts[item.key]}</div>
            <div className="text-xs opacity-75 mt-1">Click to filter</div>
          </button>
        ))}
      </div>

      <div className="flex items-center justify-between">
        <div className="flex items-center gap-2 text-sm text-slate-600">
          <span>Showing:</span>
          <span className="font-semibold text-slate-900">{filter}</span>
          {filter !== 'ALL' && (
            <button onClick={() => setFilter('ALL')} className="text-xs text-indigo-600 underline">
              Show all
            </button>
          )}
        </div>
        <button
          type="button"
          onClick={() => api.downloadCsvReport('risk')}
          className="inline-flex items-center gap-1.5 px-3.5 py-2 text-sm font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
        >
          <Download className="w-4 h-4" />
          Export Risk CSV
        </button>
      </div>

      <Card>
        {filtered.length === 0 ? (
          <EmptyState
            icon={<AlertOctagon className="w-5 h-5" />}
            title="No enrollments in this risk category"
            description="Select another category or view all enrollments."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">Student</th>
                  <th className="px-4 py-3 font-medium">Subject</th>
                  <th className="px-4 py-3 font-medium text-right">Current %</th>
                  <th className="px-4 py-3 font-medium text-right">Max Achievable</th>
                  <th className="px-4 py-3 font-medium text-right">Classes Needed</th>
                  <th className="px-4 py-3 font-medium">Risk Level</th>
                  <th className="px-4 py-3 font-medium">Assessment</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {filtered.map((r) => (
                  <tr key={`${r.studentId}-${r.subjectCode}`} className="hover:bg-slate-50/70">
                    <td className="px-4 py-3">
                      <div className="font-medium text-slate-900">{r.studentName}</div>
                      <div className="text-xs font-mono text-slate-500">
                        {r.studentId} &middot; {r.department}
                      </div>
                    </td>
                    <td className="px-4 py-3 font-medium text-slate-800">{r.subjectCode}</td>
                    <td className="px-4 py-3 text-right font-semibold text-slate-900">
                      {r.hasData ? `${r.currentPct.toFixed(2)}%` : 'N/A'}
                    </td>
                    <td className="px-4 py-3 text-right text-slate-600">
                      {r.maxPossiblePct.toFixed(2)}%
                    </td>
                    <td className="px-4 py-3 text-right text-slate-700">
                      {r.isRecoverable ? r.classesNeeded : 'Impossible'}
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
    </div>
  );
}

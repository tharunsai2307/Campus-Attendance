import React, { useEffect, useState } from 'react';
import { Database, Download, RotateCcw, Save, Settings2 } from 'lucide-react';
import {
  Bar,
  BarChart,
  CartesianGrid,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from 'recharts';
import { Card, ConfirmDialog, LoadingState } from '../components/ui';
import { api } from '../lib/api';
import type { AnalyticsPayload, SystemSettings } from '../types';

export function AnalyticsPage({
  data,
  loading,
  onRefresh,
  notify,
}: {
  data: AnalyticsPayload | null;
  loading: boolean;
  onRefresh: () => void;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [settings, setSettings] = useState<SystemSettings | null>(data?.settings || null);
  const [saving, setSaving] = useState(false);
  const [restoreConfirm, setRestoreConfirm] = useState(false);

  useEffect(() => {
    if (data?.settings) setSettings(data.settings);
  }, [data]);

  const handleSaveSettings = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!settings) return;
    setSaving(true);
    try {
      const updated = await api.updateSettings({
        minAttendancePct: Number(settings.minAttendancePct),
        safeMarginPct: Number(settings.safeMarginPct),
        warningBelowMarginPct: Number(settings.warningBelowMarginPct),
        odPolicy: Number(settings.odPolicy) as 0 | 1 | 2,
        defaultPlannedClasses: Number(settings.defaultPlannedClasses),
      });
      setSettings(updated);
      notify('success', 'Institutional settings saved to settings.dat.');
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to save settings.');
    } finally {
      setSaving(false);
    }
  };

  const handleBackup = async () => {
    try {
      const res = await api.createBackup();
      notify('success', res.message);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Backup failed.');
    }
  };

  const handleRestore = async () => {
    try {
      const res = await api.restoreBackup();
      notify('success', res.message);
      setRestoreConfirm(false);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Restore failed.');
    }
  };

  if (loading && !data) return <LoadingState />;
  if (!data) return null;

  return (
    <div className="space-y-6">
      <div className="grid grid-cols-1 lg:grid-cols-2 gap-4">
        <Card className="p-5">
          <h3 className="text-sm font-semibold text-slate-900 mb-1">
            Department-Wise Average Attendance
          </h3>
          <p className="text-xs text-slate-500 mb-4">Overall attendance % by department</p>
          <div className="h-60">
            <ResponsiveContainer width="100%" height="100%">
              <BarChart data={data.departmentStats} margin={{ top: 8, right: 12, left: -16, bottom: 0 }}>
                <CartesianGrid strokeDasharray="3 3" stroke="#e2e8f0" vertical={false} />
                <XAxis dataKey="department" tick={{ fontSize: 12, fill: '#64748b' }} />
                <YAxis domain={[0, 100]} tick={{ fontSize: 12, fill: '#64748b' }} />
                <Tooltip
                  formatter={(v: number) => [`${v.toFixed(2)}%`, 'Average']}
                  contentStyle={{ borderRadius: 8, borderColor: '#e2e8f0', fontSize: 12 }}
                />
                <Bar dataKey="avgPct" fill="#0f766e" radius={[4, 4, 0, 0]} maxBarSize={52} />
              </BarChart>
            </ResponsiveContainer>
          </div>
        </Card>

        <Card className="p-5">
          <h3 className="text-sm font-semibold text-slate-900 mb-1">
            Subject Comparison Table
          </h3>
          <p className="text-xs text-slate-500 mb-4">Average attendance, eligible, and at-risk counts</p>
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-3 py-2 font-medium">Subject</th>
                  <th className="px-3 py-2 font-medium text-right">Enrolled</th>
                  <th className="px-3 py-2 font-medium text-right">Avg %</th>
                  <th className="px-3 py-2 font-medium text-right">Eligible</th>
                  <th className="px-3 py-2 font-medium text-right">Flagged</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {data.subjectComparison.map((s) => (
                  <tr key={s.code}>
                    <td className="px-3 py-2.5">
                      <div className="font-medium text-slate-900">{s.code}</div>
                      <div className="text-xs text-slate-500 truncate max-w-[180px]">{s.name}</div>
                    </td>
                    <td className="px-3 py-2.5 text-right">{s.enrolled}</td>
                    <td className="px-3 py-2.5 text-right font-semibold">{s.avgPct.toFixed(2)}%</td>
                    <td className="px-3 py-2.5 text-right text-emerald-700">{s.eligible}</td>
                    <td className="px-3 py-2.5 text-right text-amber-700">{s.atRisk}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </Card>
      </div>

      <Card className="p-5">
        <div className="flex items-center gap-2 mb-3">
          <Download className="w-4 h-4 text-indigo-600" />
          <h3 className="text-sm font-semibold text-slate-900">Academic Reports (CSV Export)</h3>
        </div>
        <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-4 gap-3">
          {(
            [
              { type: 'eligibility', title: 'Full Eligibility Report' },
              { type: 'risk', title: 'Risk & At-Risk Report' },
              { type: 'recovery', title: 'Recovery & Skips Report' },
              { type: 'class_summary', title: 'Class Summary Report' },
            ] as const
          ).map((rep) => (
            <button
              key={rep.type}
              type="button"
              onClick={() => api.downloadCsvReport(rep.type)}
              className="flex items-center justify-between px-3.5 py-2.5 border border-slate-200 rounded-md hover:bg-slate-50 text-sm font-medium text-slate-800"
            >
              <span>{rep.title}</span>
              <Download className="w-4 h-4 text-slate-400" />
            </button>
          ))}
        </div>
      </Card>

      {settings && (
        <Card className="p-5">
          <div className="flex flex-wrap items-center justify-between gap-3 mb-4">
            <div className="flex items-center gap-2">
              <Settings2 className="w-4 h-4 text-indigo-600" />
              <div>
                <h3 className="text-sm font-semibold text-slate-900">
                  Institutional Policy & Storage Safeguards
                </h3>
                <p className="text-xs text-slate-500">
                  Changes immediately recalculate all eligibility and risk metrics in the C engine
                </p>
              </div>
            </div>
            <div className="flex gap-2">
              <button
                type="button"
                onClick={handleBackup}
                className="inline-flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
              >
                <Database className="w-3.5 h-3.5" />
                Backup .dat Files
              </button>
              <button
                type="button"
                onClick={() => setRestoreConfirm(true)}
                className="inline-flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
              >
                <RotateCcw className="w-3.5 h-3.5" />
                Restore Backup
              </button>
            </div>
          </div>

          <form onSubmit={handleSaveSettings} className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-5 gap-3 items-end">
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">
                Min Threshold (%)
              </label>
              <input
                type="number"
                step="0.5"
                min={10}
                max={100}
                value={settings.minAttendancePct}
                onChange={(e) =>
                  setSettings({ ...settings, minAttendancePct: Number(e.target.value) })
                }
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">
                Safe Margin (+%)
              </label>
              <input
                type="number"
                step="0.5"
                min={0}
                max={40}
                value={settings.safeMarginPct}
                onChange={(e) =>
                  setSettings({ ...settings, safeMarginPct: Number(e.target.value) })
                }
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">
                Warning Margin (-%)
              </label>
              <input
                type="number"
                step="0.5"
                min={0}
                max={40}
                value={settings.warningBelowMarginPct}
                onChange={(e) =>
                  setSettings({ ...settings, warningBelowMarginPct: Number(e.target.value) })
                }
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">
                On-Duty (OD) Policy
              </label>
              <select
                value={settings.odPolicy}
                onChange={(e) =>
                  setSettings({ ...settings, odPolicy: Number(e.target.value) as 0 | 1 | 2 })
                }
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              >
                <option value={0}>Count OD as Present</option>
                <option value={1}>Exclude OD from Total</option>
                <option value={2}>Count OD as Absent</option>
              </select>
            </div>
            <button
              type="submit"
              disabled={saving}
              className="inline-flex items-center justify-center gap-1.5 px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700 disabled:opacity-50"
            >
              <Save className="w-4 h-4" />
              {saving ? 'Saving...' : 'Save Settings'}
            </button>
          </form>
        </Card>
      )}

      <ConfirmDialog
        open={restoreConfirm}
        title="Restore Data Backup"
        message="Restore students, subjects, enrollments, attendance, and settings from data/backups/? Current records will be replaced."
        confirmLabel="Restore Backup"
        onConfirm={handleRestore}
        onCancel={() => setRestoreConfirm(false)}
      />
    </div>
  );
}

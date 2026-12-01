import {
  AlertTriangle,
  BookOpen,
  CheckCircle2,
  TrendingDown,
  TrendingUp,
  Users,
} from 'lucide-react';
import {
  Bar,
  BarChart,
  CartesianGrid,
  Cell,
  Pie,
  PieChart,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from 'recharts';
import { Card, EmptyState, LoadingState } from '../components/ui';
import type { AnalyticsPayload } from '../types';

const RISK_COLORS = ['#10b981', '#f59e0b', '#f97316', '#e11d48'];

export function DashboardPage({
  data,
  loading,
  onNavigate,
}: {
  data: AnalyticsPayload | null;
  loading: boolean;
  onNavigate: (tab: string) => void;
}) {
  if (loading && !data) return <LoadingState />;
  if (!data) {
    return (
      <Card className="p-6">
        <EmptyState
          icon={<AlertTriangle className="w-5 h-5" />}
          title="Unable to load dashboard"
          description="Ensure the C REST API server (CampusAttendanceServer.exe) is running on port 8080."
        />
      </Card>
    );
  }

  const { overview, subjectComparison, departmentStats, distribution, settings } = data;

  if (overview.totalStudents === 0 && overview.totalSubjects === 0) {
    return (
      <Card className="p-8">
        <EmptyState
          icon={<Users className="w-5 h-5" />}
          title="No academic records yet"
          description="Register students and add subjects to begin tracking attendance and eligibility."
          action={
            <div className="flex gap-2.5">
              <button
                onClick={() => onNavigate('students')}
                className="px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
              >
                Register Student
              </button>
              <button
                onClick={() => onNavigate('subjects')}
                className="px-4 py-2 text-sm font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
              >
                Add Subject
              </button>
            </div>
          }
        />
      </Card>
    );
  }

  const riskPieData = [
    { name: 'Safe', value: overview.enrollmentRisk.safe },
    { name: 'Warning', value: overview.enrollmentRisk.warning },
    { name: 'Critical', value: overview.enrollmentRisk.critical },
    { name: 'Ineligible', value: overview.enrollmentRisk.ineligible },
  ].filter((d) => d.value > 0);

  const atRiskTotal =
    overview.enrollmentRisk.warning +
    overview.enrollmentRisk.critical +
    overview.enrollmentRisk.ineligible;

  return (
    <div className="space-y-6">
      <div className="grid grid-cols-1 sm:grid-cols-2 lg:grid-cols-4 gap-4">
        <Card className="p-5 hover:border-slate-300">
          <div className="flex items-center justify-between">
            <span className="text-xs font-semibold uppercase tracking-wider text-slate-500">
              Registered Students
            </span>
            <div className="w-8 h-8 rounded-lg bg-indigo-50 text-indigo-600 flex items-center justify-center">
              <Users className="w-4 h-4" />
            </div>
          </div>
          <div className="mt-3 text-2xl font-bold text-slate-900 tabular-nums">
            {overview.totalStudents}
          </div>
          <p className="text-xs text-slate-500 mt-1">
            {overview.eligibleStudents} eligible overall (&ge;{settings.minAttendancePct}%)
          </p>
        </Card>

        <Card className="p-5 hover:border-slate-300">
          <div className="flex items-center justify-between">
            <span className="text-xs font-semibold uppercase tracking-wider text-slate-500">
              Active Subjects
            </span>
            <div className="w-8 h-8 rounded-lg bg-sky-50 text-sky-600 flex items-center justify-center">
              <BookOpen className="w-4 h-4" />
            </div>
          </div>
          <div className="mt-3 text-2xl font-bold text-slate-900 tabular-nums">
            {overview.totalSubjects}
          </div>
          <p className="text-xs text-slate-500 mt-1">
            {overview.totalEnrollments} enrollments &middot; {overview.totalAttendanceRecords} records
          </p>
        </Card>

        <Card className="p-5 hover:border-slate-300">
          <div className="flex items-center justify-between">
            <span className="text-xs font-semibold uppercase tracking-wider text-slate-500">
              Campus Average
            </span>
            <div className="w-8 h-8 rounded-lg bg-emerald-50 text-emerald-600 flex items-center justify-center">
              <CheckCircle2 className="w-4 h-4" />
            </div>
          </div>
          <div className="mt-3 text-2xl font-bold text-slate-900 tabular-nums">
            {overview.campusAveragePct.toFixed(1)}%
          </div>
          <p className="text-xs text-slate-500 mt-1">
            Policy: {settings.odPolicyLabel}
          </p>
        </Card>

        <Card className="p-5 hover:border-slate-300">
          <div className="flex items-center justify-between">
            <span className="text-xs font-semibold uppercase tracking-wider text-slate-500">
              Flagged Enrollments
            </span>
            <div className="w-8 h-8 rounded-lg bg-amber-50 text-amber-600 flex items-center justify-center">
              <AlertTriangle className="w-4 h-4" />
            </div>
          </div>
          <div className="mt-3 text-2xl font-bold text-slate-900 tabular-nums">{atRiskTotal}</div>
          <p className="text-xs text-slate-500 mt-1">
            {overview.enrollmentRisk.critical} critical &middot; {overview.enrollmentRisk.ineligible} ineligible
          </p>
        </Card>
      </div>

      <div className="grid grid-cols-1 lg:grid-cols-3 gap-4">
        <Card className="p-5 lg:col-span-2">
          <div className="flex items-center justify-between mb-4">
            <div>
              <h3 className="text-sm font-semibold text-slate-900">
                Subject-Wise Average Attendance
              </h3>
              <p className="text-xs text-slate-500">
                Computed directly by C eligibility engine
              </p>
            </div>
            <button
              onClick={() => onNavigate('eligibility')}
              className="text-xs font-medium text-indigo-600 hover:text-indigo-700"
            >
              View Eligibility &rarr;
            </button>
          </div>
          <div className="h-64">
            <ResponsiveContainer width="100%" height="100%">
              <BarChart data={subjectComparison} margin={{ top: 8, right: 12, left: -16, bottom: 0 }}>
                <CartesianGrid strokeDasharray="3 3" stroke="#e2e8f0" vertical={false} />
                <XAxis dataKey="code" tick={{ fontSize: 12, fill: '#64748b' }} />
                <YAxis domain={[0, 100]} tick={{ fontSize: 12, fill: '#64748b' }} />
                <Tooltip
                  formatter={(value: number) => [`${value.toFixed(2)}%`, 'Avg Attendance']}
                  contentStyle={{ borderRadius: 8, borderColor: '#e2e8f0', fontSize: 12 }}
                />
                <Bar dataKey="avgPct" fill="#4f46e5" radius={[4, 4, 0, 0]} maxBarSize={48} />
              </BarChart>
            </ResponsiveContainer>
          </div>
        </Card>

        <Card className="p-5">
          <div className="flex items-center justify-between mb-4">
            <div>
              <h3 className="text-sm font-semibold text-slate-900">Enrollment Risk Split</h3>
              <p className="text-xs text-slate-500">Across {overview.totalEnrollments} enrollments</p>
            </div>
            <button
              onClick={() => onNavigate('risk')}
              className="text-xs font-medium text-indigo-600 hover:text-indigo-700"
            >
              Details &rarr;
            </button>
          </div>
          <div className="h-52">
            <ResponsiveContainer width="100%" height="100%">
              <PieChart>
                <Pie
                  data={riskPieData}
                  dataKey="value"
                  nameKey="name"
                  cx="50%"
                  cy="50%"
                  innerRadius={48}
                  outerRadius={76}
                  paddingAngle={2}
                >
                  {riskPieData.map((entry) => {
                    const idx =
                      entry.name === 'Safe'
                        ? 0
                        : entry.name === 'Warning'
                        ? 1
                        : entry.name === 'Critical'
                        ? 2
                        : 3;
                    return <Cell key={entry.name} fill={RISK_COLORS[idx]} />;
                  })}
                </Pie>
                <Tooltip contentStyle={{ borderRadius: 8, borderColor: '#e2e8f0', fontSize: 12 }} />
              </PieChart>
            </ResponsiveContainer>
          </div>
          <div className="grid grid-cols-2 gap-2 mt-2 text-xs">
            <div className="flex items-center justify-between px-2 py-1 rounded bg-emerald-50 text-emerald-700">
              <span>Safe</span>
              <span className="font-semibold">{overview.enrollmentRisk.safe}</span>
            </div>
            <div className="flex items-center justify-between px-2 py-1 rounded bg-amber-50 text-amber-700">
              <span>Warning</span>
              <span className="font-semibold">{overview.enrollmentRisk.warning}</span>
            </div>
            <div className="flex items-center justify-between px-2 py-1 rounded bg-orange-50 text-orange-700">
              <span>Critical</span>
              <span className="font-semibold">{overview.enrollmentRisk.critical}</span>
            </div>
            <div className="flex items-center justify-between px-2 py-1 rounded bg-rose-50 text-rose-700">
              <span>Ineligible</span>
              <span className="font-semibold">{overview.enrollmentRisk.ineligible}</span>
            </div>
          </div>
        </Card>
      </div>

      <div className="grid grid-cols-1 lg:grid-cols-3 gap-4">
        <Card className="p-5">
          <h3 className="text-sm font-semibold text-slate-900 mb-3">Attendance Distribution</h3>
          <div className="space-y-2.5">
            {distribution.map((b) => {
              const pct = overview.studentsWithData
                ? Math.round((b.count / overview.studentsWithData) * 100)
                : 0;
              return (
                <div key={b.range}>
                  <div className="flex justify-between text-xs text-slate-600 mb-1">
                    <span>{b.range}</span>
                    <span className="font-medium text-slate-900">{b.count} student(s)</span>
                  </div>
                  <div className="h-2 bg-slate-100 rounded-full overflow-hidden">
                    <div
                      className="h-full bg-indigo-600 rounded-full"
                      style={{ width: `${pct}%` }}
                    />
                  </div>
                </div>
              );
            })}
          </div>
        </Card>

        <Card className="p-5">
          <h3 className="text-sm font-semibold text-slate-900 mb-3">Department Summary</h3>
          <div className="divide-y divide-slate-100">
            {departmentStats.map((d) => (
              <div key={d.department} className="py-2.5 flex items-center justify-between text-sm">
                <div>
                  <div className="font-medium text-slate-900">{d.department}</div>
                  <div className="text-xs text-slate-500">
                    {d.students} student(s) &middot; {d.eligible} eligible
                  </div>
                </div>
                <span className="text-sm font-semibold text-slate-900">
                  {d.avgPct.toFixed(1)}%
                </span>
              </div>
            ))}
          </div>
        </Card>

        <Card className="p-5">
          <h3 className="text-sm font-semibold text-slate-900 mb-3">Attendance Extremes</h3>
          <div className="space-y-3">
            {overview.highestStudent && (
              <div className="p-3 rounded-md bg-emerald-50/60 border border-emerald-200 flex items-center justify-between">
                <div className="flex items-center gap-2.5">
                  <TrendingUp className="w-4 h-4 text-emerald-600" />
                  <div>
                    <div className="text-xs text-emerald-700 font-medium">Highest Attendance</div>
                    <div className="text-sm font-semibold text-slate-900">
                      {overview.highestStudent.name} ({overview.highestStudent.id})
                    </div>
                  </div>
                </div>
                <span className="text-sm font-bold text-emerald-700">
                  {overview.highestStudent.pct.toFixed(2)}%
                </span>
              </div>
            )}
            {overview.lowestStudent && (
              <div className="p-3 rounded-md bg-rose-50/60 border border-rose-200 flex items-center justify-between">
                <div className="flex items-center gap-2.5">
                  <TrendingDown className="w-4 h-4 text-rose-600" />
                  <div>
                    <div className="text-xs text-rose-700 font-medium">Lowest Attendance</div>
                    <div className="text-sm font-semibold text-slate-900">
                      {overview.lowestStudent.name} ({overview.lowestStudent.id})
                    </div>
                  </div>
                </div>
                <span className="text-sm font-bold text-rose-700">
                  {overview.lowestStudent.pct.toFixed(2)}%
                </span>
              </div>
            )}
          </div>
        </Card>
      </div>
    </div>
  );
}

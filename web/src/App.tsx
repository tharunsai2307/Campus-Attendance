import { useCallback, useEffect, useState } from 'react';
import {
  AlertTriangle,
  BarChart3,
  BookOpen,
  CalendarCheck,
  FileCheck2,
  GraduationCap,
  LayoutDashboard,
  LogOut,
  Menu,
  PanelLeftClose,
  PanelLeftOpen,
  RefreshCw,
  ShieldCheck,
  Users,
} from 'lucide-react';
import { LoadingState, ToastContainer, type ToastItem } from './components/ui';
import { api, getStoredToken, setStoredToken } from './lib/api';
import { trackPageView } from './lib/firebase';
import { AnalyticsPage } from './pages/AnalyticsPage';
import { AttendancePage } from './pages/AttendancePage';
import { DashboardPage } from './pages/DashboardPage';
import { EligibilityPage } from './pages/EligibilityPage';
import { LoginPage } from './pages/LoginPage';
import { OdRequestsPage } from './pages/OdRequestsPage';
import { RiskPage } from './pages/RiskPage';
import { StudentPortalPage } from './pages/StudentPortalPage';
import { StudentsPage } from './pages/StudentsPage';
import { SubjectsPage } from './pages/SubjectsPage';
import type { AnalyticsPayload, AuthUser, Student, Subject } from './types';

type TabKey =
  | 'dashboard'
  | 'students'
  | 'subjects'
  | 'attendance'
  | 'od-requests'
  | 'eligibility'
  | 'risk'
  | 'analytics';

const ADMIN_NAV_ITEMS: Array<{ key: TabKey; label: string; icon: typeof LayoutDashboard }> = [
  { key: 'dashboard', label: 'Dashboard', icon: LayoutDashboard },
  { key: 'students', label: 'Students', icon: Users },
  { key: 'subjects', label: 'Subjects', icon: BookOpen },
  { key: 'attendance', label: 'Attendance', icon: CalendarCheck },
  { key: 'od-requests', label: 'OD Requests', icon: FileCheck2 },
  { key: 'eligibility', label: 'Eligibility', icon: ShieldCheck },
  { key: 'risk', label: 'Risk Analysis', icon: AlertTriangle },
  { key: 'analytics', label: 'Analytics', icon: BarChart3 },
];

const FACULTY_NAV_ITEMS: Array<{ key: TabKey; label: string; icon: typeof LayoutDashboard }> = [
  { key: 'subjects', label: 'My Subjects', icon: BookOpen },
  { key: 'attendance', label: 'Mark Attendance', icon: CalendarCheck },
  { key: 'od-requests', label: 'OD Requests', icon: FileCheck2 },
  { key: 'eligibility', label: 'Eligibility', icon: ShieldCheck },
  { key: 'risk', label: 'Risk Analysis', icon: AlertTriangle },
];

export default function App() {
  const [user, setUser] = useState<AuthUser | null>(null);
  const [authChecking, setAuthChecking] = useState(true);

  const [activeTab, setActiveTab] = useState<TabKey>('dashboard');
  const [collapsed, setCollapsed] = useState(false);
  const [mobileOpen, setMobileOpen] = useState(false);

  const [dashboard, setDashboard] = useState<AnalyticsPayload | null>(null);
  const [students, setStudents] = useState<Student[]>([]);
  const [subjects, setSubjects] = useState<Subject[]>([]);
  const [pendingOdCount, setPendingOdCount] = useState(0);
  const [loading, setLoading] = useState(false);
  const [backendOnline, setBackendOnline] = useState(true);
  const [toasts, setToasts] = useState<ToastItem[]>([]);

  const notify = useCallback((type: ToastItem['type'], message: string) => {
    const id = Date.now() + Math.floor(Math.random() * 1000);
    setToasts((prev) => [...prev, { id, type, message }]);
    setTimeout(() => {
      setToasts((prev) => prev.filter((t) => t.id !== id));
    }, 4500);
  }, []);

  useEffect(() => {
    const token = getStoredToken();
    if (!token) {
      setAuthChecking(false);
      return;
    }
    api
      .getMe()
      .then((me) => {
        setUser({ ...me, token });
        setBackendOnline(true);
      })
      .catch(() => {
        setStoredToken(null);
        setUser(null);
      })
      .finally(() => setAuthChecking(false));
  }, []);

  const refreshAdminData = useCallback(async () => {
    if (!user || user.role === 'STUDENT') return;
    setLoading(true);
    try {
      const [dash, st, sub, pendingOd] = await Promise.all([
        user.role === 'ADMIN' ? api.getDashboard() : Promise.resolve(null),
        api.getStudents(),
        api.getSubjects(),
        api.getOdRequests({ status: 'PENDING' }),
      ]);
      if (dash) setDashboard(dash);
      setStudents(st);
      setSubjects(sub);
      setPendingOdCount(pendingOd.length);
      setBackendOnline(true);
    } catch (err) {
      setBackendOnline(false);
      notify('error', err instanceof Error ? err.message : 'Cannot reach Firebase DB.');
    } finally {
      setLoading(false);
    }
  }, [user, notify]);

  useEffect(() => {
    if (user?.role === 'ADMIN') {
      setActiveTab((prev) => (prev ? prev : 'dashboard'));
      refreshAdminData();
    } else if (user?.role === 'FACULTY') {
      setActiveTab('subjects');
      refreshAdminData();
    }
  }, [user, refreshAdminData]);

  useEffect(() => {
    trackPageView(user ? `${user.role}:${activeTab}` : 'login');
  }, [user, activeTab]);

  const handleLogout = async () => {
    try {
      await api.logout();
    } catch {
      // ignore
    }
    setStoredToken(null);
    setUser(null);
    setDashboard(null);
    setStudents([]);
    setSubjects([]);
    notify('info', 'Signed out.');
  };

  if (authChecking) {
    return (
      <div className="min-h-screen flex items-center justify-center bg-slate-50">
        <LoadingState label="Checking session..." />
      </div>
    );
  }

  if (!user) {
    return (
      <>
        <LoginPage onAuthSuccess={setUser} notify={notify} />
        <ToastContainer
          toasts={toasts}
          onDismiss={(id) => setToasts((prev) => prev.filter((t) => t.id !== id))}
        />
      </>
    );
  }

  if (user.role === 'STUDENT') {
    return (
      <div className="min-h-screen bg-slate-50 text-slate-900 flex flex-col">
        <header className="h-14 bg-white border-b border-slate-200 px-4 lg:px-6 flex items-center justify-between sticky top-0 z-20">
          <div className="flex items-center gap-2.5">
            <div className="w-8 h-8 rounded-md bg-indigo-600 text-white flex items-center justify-center">
              <GraduationCap className="w-4 h-4" />
            </div>
            <div>
              <div className="text-sm font-semibold text-slate-900">Student Portal</div>
              <div className="text-[11px] text-slate-500">
                {user.fullName} ({user.studentId})
              </div>
            </div>
          </div>
          <button
            onClick={handleLogout}
            className="inline-flex items-center gap-1.5 px-3 py-1.5 text-xs font-medium bg-white border border-slate-300 text-slate-700 rounded-md hover:bg-slate-50"
          >
            <LogOut className="w-3.5 h-3.5" />
            Sign Out
          </button>
        </header>
        <main className="flex-1 p-4 lg:p-6 max-w-6xl w-full mx-auto">
          <StudentPortalPage user={user} notify={notify} />
        </main>
        <ToastContainer
          toasts={toasts}
          onDismiss={(id) => setToasts((prev) => prev.filter((t) => t.id !== id))}
        />
      </div>
    );
  }

  const navItems = user.role === 'FACULTY' ? FACULTY_NAV_ITEMS : ADMIN_NAV_ITEMS;
  const currentNav = navItems.find((n) => n.key === activeTab) || navItems[0];

  return (
    <div className="min-h-screen flex bg-slate-50 text-slate-900">
      {mobileOpen && (
        <div
          className="fixed inset-0 z-30 bg-slate-900/40 lg:hidden"
          onClick={() => setMobileOpen(false)}
        />
      )}

      <aside
        className={`fixed lg:sticky top-0 left-0 z-40 h-screen bg-slate-950 text-slate-300 border-r border-slate-800/80 flex flex-col transition-all duration-200 ${
          collapsed ? 'w-16' : 'w-64'
        } ${mobileOpen ? 'translate-x-0' : '-translate-x-full lg:translate-x-0'}`}
      >
        <div className="h-16 px-4 flex items-center justify-between border-b border-slate-800/80">
          <div className="flex items-center gap-3 overflow-hidden">
            <div className="w-8 h-8 rounded-lg bg-indigo-600 text-white flex items-center justify-center shrink-0 shadow-xs">
              <GraduationCap className="w-4 h-4" />
            </div>
            {!collapsed && (
              <div className="leading-tight truncate">
                <div className="text-sm font-bold text-white truncate">CampusPulse</div>
                <div className="text-[11px] text-slate-400 truncate">
                  {user.role === 'FACULTY' ? 'Faculty Portal' : 'Admin Console'}
                </div>
              </div>
            )}
          </div>
          <button
            onClick={() => setCollapsed(!collapsed)}
            className="hidden lg:inline-flex p-1.5 text-slate-400 hover:text-white hover:bg-slate-800 rounded-lg transition-colors"
            title={collapsed ? 'Expand sidebar' : 'Collapse sidebar'}
          >
            {collapsed ? (
              <PanelLeftOpen className="w-4 h-4" />
            ) : (
              <PanelLeftClose className="w-4 h-4" />
            )}
          </button>
        </div>

        <nav className="flex-1 p-3 space-y-1 overflow-y-auto">
          {navItems.map((item) => {
            const Icon = item.icon;
            const active = activeTab === item.key;
            return (
              <button
                key={item.key}
                onClick={() => {
                  setActiveTab(item.key);
                  setMobileOpen(false);
                }}
                title={collapsed ? item.label : undefined}
                className={`w-full flex items-center gap-3 px-3 py-2.5 rounded-lg text-sm font-medium transition-all ${
                  active
                    ? 'bg-indigo-600 text-white shadow-xs'
                    : 'text-slate-400 hover:bg-slate-900 hover:text-slate-100'
                }`}
              >
                <Icon className="w-4 h-4 shrink-0" />
                {!collapsed && <span className="truncate flex-1 text-left">{item.label}</span>}
                {!collapsed && item.key === 'od-requests' && pendingOdCount > 0 && (
                  <span className="px-1.5 py-0.5 text-[10px] font-bold rounded-full bg-amber-400 text-slate-950">
                    {pendingOdCount}
                  </span>
                )}
              </button>
            );
          })}
        </nav>

        <div className="p-3 border-t border-slate-800/80 text-xs text-slate-400 space-y-2.5">
          {!collapsed && (
            <div className="px-1">
              <div className="font-semibold text-slate-100 truncate">{user.fullName}</div>
              <div className="flex items-center gap-1.5 mt-1 text-[11px]">
                <span
                  className={`w-2 h-2 rounded-full ${
                    backendOnline ? 'bg-emerald-400' : 'bg-rose-400'
                  }`}
                />
                <span>{backendOnline ? 'Firebase DB Connected' : 'Offline'}</span>
              </div>
            </div>
          )}
          <button
            onClick={handleLogout}
            title="Sign Out"
            className="w-full inline-flex items-center justify-center gap-1.5 px-3 py-2 text-xs font-medium text-slate-200 bg-slate-900 hover:bg-slate-800 border border-slate-800 rounded-lg transition-colors"
          >
            <LogOut className="w-3.5 h-3.5" />
            {!collapsed && <span>Sign Out</span>}
          </button>
        </div>
      </aside>

      <div className="flex-1 flex flex-col min-w-0">
        <header className="h-16 bg-white/90 backdrop-blur-md border-b border-slate-200/80 px-4 lg:px-8 flex items-center justify-between sticky top-0 z-20">
          <div className="flex items-center gap-3">
            <button
              onClick={() => setMobileOpen(true)}
              className="lg:hidden p-1.5 text-slate-600 hover:bg-slate-100 rounded-lg"
              aria-label="Open menu"
            >
              <Menu className="w-5 h-5" />
            </button>
            <div>
              <h1 className="text-base font-bold text-slate-900">{currentNav.label}</h1>
            </div>
          </div>

          <div className="flex items-center gap-2.5">
            <span className="hidden sm:inline-flex items-center px-2.5 py-1 rounded-full text-[11px] font-semibold bg-indigo-50 text-indigo-700 border border-indigo-200/70">
              {user.role}
            </span>
            {dashboard?.settings && (
              <span className="hidden md:inline-flex items-center px-2.5 py-1 rounded-full text-[11px] font-medium bg-slate-100 text-slate-700">
                Min Threshold: {dashboard.settings.minAttendancePct}%
              </span>
            )}
            <button
              onClick={refreshAdminData}
              className="inline-flex items-center gap-1.5 px-3 py-1.5 text-xs font-semibold bg-white border border-slate-200 text-slate-700 rounded-lg hover:bg-slate-50 shadow-2xs transition-all"
            >
              <RefreshCw className={`w-3.5 h-3.5 ${loading ? 'animate-spin' : ''}`} />
              Refresh
            </button>
          </div>
        </header>

        <main className="flex-1 p-4 lg:p-8 max-w-7xl w-full mx-auto animate-fadeIn">
          {activeTab === 'dashboard' && (
            <DashboardPage
              data={dashboard}
              loading={loading}
              onNavigate={(tab) => setActiveTab(tab as TabKey)}
            />
          )}
          {activeTab === 'students' && (
            <StudentsPage
              students={students}
              loading={loading}
              onRefresh={refreshAdminData}
              notify={notify}
            />
          )}
          {activeTab === 'subjects' && (
            <SubjectsPage
              subjects={subjects}
              students={students}
              loading={loading}
              readOnly={user.role === 'FACULTY'}
              onRefresh={refreshAdminData}
              notify={notify}
            />
          )}
          {activeTab === 'attendance' && (
            <AttendancePage
              subjects={subjects}
              students={students}
              onRefreshDashboard={refreshAdminData}
              notify={notify}
            />
          )}
          {activeTab === 'od-requests' && (
            <OdRequestsPage onRefreshDashboard={refreshAdminData} notify={notify} />
          )}
          {activeTab === 'eligibility' && (
            <EligibilityPage students={students} subjects={subjects} notify={notify} />
          )}
          {activeTab === 'risk' && <RiskPage notify={notify} />}
          {activeTab === 'analytics' && (
            <AnalyticsPage
              data={dashboard}
              loading={loading}
              onRefresh={refreshAdminData}
              notify={notify}
            />
          )}
        </main>
      </div>

      <ToastContainer
        toasts={toasts}
        onDismiss={(id) => setToasts((prev) => prev.filter((t) => t.id !== id))}
      />
    </div>
  );
}

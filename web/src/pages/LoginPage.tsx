import React, { useState } from 'react';
import {
  Activity,
  BookOpenCheck,
  CheckCircle2,
  FileCheck2,
  GraduationCap,
  Lock,
  Shield,
  ShieldCheck,
  User,
  UserPlus,
} from 'lucide-react';
import { Card } from '../components/ui';
import { api, setStoredToken } from '../lib/api';
import type { AuthUser, UserRole } from '../types';

export function LoginPage({
  onAuthSuccess,
  notify,
}: {
  onAuthSuccess: (user: AuthUser) => void;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [mode, setMode] = useState<'login' | 'register'>('login');
  const [role, setRole] = useState<UserRole>('ADMIN');
  const [username, setUsername] = useState('');
  const [fullName, setFullName] = useState('');
  const [studentId, setStudentId] = useState('');
  const [password, setPassword] = useState('');
  const [submitting, setSubmitting] = useState(false);

  const handleSubmit = async (e: React.FormEvent) => {
    e.preventDefault();
    setSubmitting(true);
    try {
      if (mode === 'login') {
        const res = await api.login({ username, password, expectedRole: role });
        setStoredToken(res.token);
        onAuthSuccess(res);
        notify('success', `Welcome back, ${res.fullName}.`);
      } else {
        const res = await api.register({
          username: role === 'STUDENT' ? studentId : username,
          fullName: role === 'STUDENT' ? undefined : fullName,
          password,
          role,
          studentId: role === 'STUDENT' ? studentId : undefined,
        });
        setStoredToken(res.token);
        onAuthSuccess(res);
        notify('success', `Account created for ${res.fullName}.`);
      }
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Authentication failed.');
    } finally {
      setSubmitting(false);
    }
  };

  const handleTestLogin = async (testRole: UserRole) => {
    setSubmitting(true);
    try {
      const res = await api.testLogin(testRole);
      setStoredToken(res.token);
      onAuthSuccess(res);
      notify('success', `Signed in as ${res.fullName} (${res.role}).`);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Test login failed.');
    } finally {
      setSubmitting(false);
    }
  };

  const roleLabel =
    role === 'ADMIN' ? 'Admin' : role === 'FACULTY' ? 'Faculty' : 'Student';

  return (
    <div className="min-h-screen grid grid-cols-1 lg:grid-cols-12 bg-slate-50">
      {/* Left Brand / Feature Panel */}
      <div className="hidden lg:flex lg:col-span-5 bg-slate-950 text-white p-10 flex-col justify-between relative overflow-hidden">
        <div
          className="absolute inset-0 opacity-20 pointer-events-none"
          style={{
            backgroundImage:
              'radial-gradient(#4f46e5 1px, transparent 1px)',
            backgroundSize: '24px 24px',
          }}
        />
        <div className="relative z-10">
          <div className="inline-flex items-center gap-2.5 px-3 py-1.5 rounded-full bg-indigo-500/15 border border-indigo-400/25 text-indigo-300 text-xs font-medium mb-8">
            <GraduationCap className="w-4 h-4" />
            CampusPulse Academic Platform
          </div>
          <h1 className="text-3xl font-bold tracking-tight leading-tight text-white">
            Campus Attendance &amp; Eligibility Analyzer
          </h1>
          <p className="text-slate-400 text-sm mt-3 leading-relaxed max-w-md">
            Real-time attendance tracking, institutional 75% eligibility forecasting,
            On-Duty approval workflows, and deadlock-free course registration.
          </p>

          <div className="mt-10 space-y-5">
            {[
              {
                icon: ShieldCheck,
                title: 'Subject-Wise Eligibility Engine',
                desc: 'Calculates consecutive classes needed, safe skips, and recoverability.',
              },
              {
                icon: FileCheck2,
                title: 'On-Duty (OD) Approval Pipeline',
                desc: 'Students apply for OD; Faculty/Admin review updates attendance automatically.',
              },
              {
                icon: Activity,
                title: 'Atomic Course Floating & Selection',
                desc: 'Transaction-locked seat capacity prevents over-enrollment and race conditions.',
              },
            ].map((feat) => {
              const Icon = feat.icon;
              return (
                <div key={feat.title} className="flex items-start gap-3.5">
                  <div className="w-9 h-9 rounded-lg bg-slate-900 border border-slate-800 flex items-center justify-center shrink-0 text-indigo-400">
                    <Icon className="w-4 h-4" />
                  </div>
                  <div>
                    <div className="text-sm font-semibold text-slate-100">{feat.title}</div>
                    <div className="text-xs text-slate-400 mt-0.5 leading-relaxed">
                      {feat.desc}
                    </div>
                  </div>
                </div>
              );
            })}
          </div>
        </div>

        <div className="relative z-10 pt-8 border-t border-slate-800/80 flex items-center justify-between text-xs text-slate-400">
          <span className="inline-flex items-center gap-1.5">
            <CheckCircle2 className="w-3.5 h-3.5 text-emerald-400" />
            Cloud Firestore Synced
          </span>
          <span>Admin &middot; Faculty &middot; Student</span>
        </div>
      </div>

      {/* Right Interactive Auth Panel */}
      <div className="lg:col-span-7 flex flex-col justify-center items-center p-5 sm:p-8">
        <div className="w-full max-w-md space-y-5 animate-fadeIn">
          <div className="lg:hidden text-center">
            <div className="inline-flex items-center justify-center w-11 h-11 rounded-xl bg-indigo-600 text-white mb-3 shadow-sm">
              <GraduationCap className="w-6 h-6" />
            </div>
            <h1 className="text-xl font-bold text-slate-900">
              Campus Attendance &amp; Eligibility Analyzer
            </h1>
          </div>

          <div>
            <h2 className="text-xl font-bold text-slate-900">
              {mode === 'login' ? 'Sign in to your portal' : 'Create your account'}
            </h2>
            <p className="text-sm text-slate-500 mt-1">
              Select your role below or use a one-click demo account.
            </p>
          </div>

          <Card className="p-6 space-y-5">
            <div className="grid grid-cols-2 gap-1 p-1 bg-slate-100 rounded-lg text-xs font-semibold">
              <button
                type="button"
                onClick={() => setMode('login')}
                className={`py-2 rounded-md transition-all ${
                  mode === 'login'
                    ? 'bg-white text-slate-900 shadow-xs'
                    : 'text-slate-600 hover:text-slate-900'
                }`}
              >
                Sign In
              </button>
              <button
                type="button"
                onClick={() => setMode('register')}
                className={`py-2 rounded-md transition-all ${
                  mode === 'register'
                    ? 'bg-white text-slate-900 shadow-xs'
                    : 'text-slate-600 hover:text-slate-900'
                }`}
              >
                Create Account
              </button>
            </div>

            <div className="grid grid-cols-3 gap-2">
              <button
                type="button"
                onClick={() => setRole('ADMIN')}
                className={`flex items-center justify-center gap-1.5 py-2.5 px-2 rounded-lg border text-xs font-semibold transition-all ${
                  role === 'ADMIN'
                    ? 'border-indigo-600 bg-indigo-50 text-indigo-700 ring-1 ring-indigo-600/20'
                    : 'border-slate-200 bg-white text-slate-600 hover:bg-slate-50'
                }`}
              >
                <Shield className="w-3.5 h-3.5" />
                Admin
              </button>
              <button
                type="button"
                onClick={() => setRole('FACULTY')}
                className={`flex items-center justify-center gap-1.5 py-2.5 px-2 rounded-lg border text-xs font-semibold transition-all ${
                  role === 'FACULTY'
                    ? 'border-indigo-600 bg-indigo-50 text-indigo-700 ring-1 ring-indigo-600/20'
                    : 'border-slate-200 bg-white text-slate-600 hover:bg-slate-50'
                }`}
              >
                <BookOpenCheck className="w-3.5 h-3.5" />
                Faculty
              </button>
              <button
                type="button"
                onClick={() => setRole('STUDENT')}
                className={`flex items-center justify-center gap-1.5 py-2.5 px-2 rounded-lg border text-xs font-semibold transition-all ${
                  role === 'STUDENT'
                    ? 'border-indigo-600 bg-indigo-50 text-indigo-700 ring-1 ring-indigo-600/20'
                    : 'border-slate-200 bg-white text-slate-600 hover:bg-slate-50'
                }`}
              >
                <User className="w-3.5 h-3.5" />
                Student
              </button>
            </div>

            <form onSubmit={handleSubmit} className="space-y-3.5">
              {mode === 'login' ? (
                <div>
                  <label className="block text-xs font-medium text-slate-700 mb-1">
                    {role === 'STUDENT'
                      ? 'Student ID'
                      : role === 'FACULTY'
                      ? 'Faculty ID / Username'
                      : 'Admin Username'}
                  </label>
                  <input
                    required
                    value={username}
                    onChange={(e) => setUsername(e.target.value)}
                    placeholder={
                      role === 'STUDENT'
                        ? 'e.g., STU001'
                        : role === 'FACULTY'
                        ? 'e.g., FAC001'
                        : 'e.g., admin'
                    }
                    className="w-full px-3.5 py-2.5 text-sm border border-slate-300 rounded-lg focus:outline-none focus:ring-2 focus:ring-indigo-500 focus:border-indigo-500"
                  />
                </div>
              ) : role === 'STUDENT' ? (
                <div>
                  <label className="block text-xs font-medium text-slate-700 mb-1">
                    Registered Student ID
                  </label>
                  <input
                    required
                    value={studentId}
                    onChange={(e) => setStudentId(e.target.value)}
                    placeholder="Must match a student registered by Admin"
                    className="w-full px-3.5 py-2.5 text-sm border border-slate-300 rounded-lg focus:outline-none focus:ring-2 focus:ring-indigo-500"
                  />
                </div>
              ) : (
                <>
                  <div>
                    <label className="block text-xs font-medium text-slate-700 mb-1">
                      {role === 'FACULTY' ? 'Faculty ID / Username' : 'Admin Username'}
                    </label>
                    <input
                      required
                      value={username}
                      onChange={(e) => setUsername(e.target.value)}
                      placeholder={role === 'FACULTY' ? 'e.g., FAC001' : 'e.g., admin2'}
                      className="w-full px-3.5 py-2.5 text-sm border border-slate-300 rounded-lg focus:outline-none focus:ring-2 focus:ring-indigo-500"
                    />
                  </div>
                  <div>
                    <label className="block text-xs font-medium text-slate-700 mb-1">
                      Full Name {role === 'FACULTY' && '(used to match assigned subjects)'}
                    </label>
                    <input
                      required
                      value={fullName}
                      onChange={(e) => setFullName(e.target.value)}
                      placeholder={role === 'FACULTY' ? 'e.g., Dr. R. Kulkarni' : 'Administrator Name'}
                      className="w-full px-3.5 py-2.5 text-sm border border-slate-300 rounded-lg focus:outline-none focus:ring-2 focus:ring-indigo-500"
                    />
                  </div>
                </>
              )}

              <div>
                <label className="block text-xs font-medium text-slate-700 mb-1">Password</label>
                <div className="relative">
                  <Lock className="w-4 h-4 text-slate-400 absolute left-3.5 top-1/2 -translate-y-1/2" />
                  <input
                    type="password"
                    required
                    minLength={4}
                    value={password}
                    onChange={(e) => setPassword(e.target.value)}
                    placeholder="Enter password (min 4 characters)"
                    className="w-full pl-10 pr-3.5 py-2.5 text-sm border border-slate-300 rounded-lg focus:outline-none focus:ring-2 focus:ring-indigo-500"
                  />
                </div>
              </div>

              <button
                type="submit"
                disabled={submitting}
                className="w-full inline-flex items-center justify-center gap-2 py-2.5 px-4 text-sm font-semibold bg-indigo-600 text-white rounded-lg hover:bg-indigo-700 active:scale-[0.99] transition-all shadow-xs disabled:opacity-50"
              >
                {mode === 'register' && <UserPlus className="w-4 h-4" />}
                {submitting
                  ? 'Please wait...'
                  : mode === 'login'
                  ? `Sign In as ${roleLabel}`
                  : `Register ${roleLabel} Account`}
              </button>
            </form>

            <div className="pt-4 border-t border-slate-100 space-y-2.5">
              <div className="text-[11px] font-semibold uppercase tracking-wider text-slate-400 text-center">
                One-Click Demo Access
              </div>
              <div className="grid grid-cols-3 gap-2">
                <button
                  type="button"
                  disabled={submitting}
                  onClick={() => handleTestLogin('ADMIN')}
                  className="inline-flex items-center justify-center gap-1.5 py-2 px-2 text-xs font-semibold bg-slate-50 hover:bg-indigo-50 hover:text-indigo-700 hover:border-indigo-200 text-slate-700 rounded-lg border border-slate-200 transition-all disabled:opacity-50"
                >
                  <Shield className="w-3.5 h-3.5 text-indigo-600" />
                  Admin
                </button>
                <button
                  type="button"
                  disabled={submitting}
                  onClick={() => handleTestLogin('FACULTY')}
                  className="inline-flex items-center justify-center gap-1.5 py-2 px-2 text-xs font-semibold bg-slate-50 hover:bg-indigo-50 hover:text-indigo-700 hover:border-indigo-200 text-slate-700 rounded-lg border border-slate-200 transition-all disabled:opacity-50"
                >
                  <BookOpenCheck className="w-3.5 h-3.5 text-indigo-600" />
                  Faculty
                </button>
                <button
                  type="button"
                  disabled={submitting}
                  onClick={() => handleTestLogin('STUDENT')}
                  className="inline-flex items-center justify-center gap-1.5 py-2 px-2 text-xs font-semibold bg-slate-50 hover:bg-indigo-50 hover:text-indigo-700 hover:border-indigo-200 text-slate-700 rounded-lg border border-slate-200 transition-all disabled:opacity-50"
                >
                  <User className="w-3.5 h-3.5 text-indigo-600" />
                  Student
                </button>
              </div>
              <div className="text-[11px] text-slate-400 text-center">
                <span className="font-mono">admin/admin123</span> &middot;{' '}
                <span className="font-mono">FAC001/faculty123</span> &middot;{' '}
                <span className="font-mono">STU001/student123</span>
              </div>
            </div>
          </Card>
        </div>
      </div>
    </div>
  );
}

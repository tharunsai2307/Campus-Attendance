import React, { useMemo, useState } from 'react';
import { Edit2, Plus, Search, Trash2, Users } from 'lucide-react';
import { Card, ConfirmDialog, EmptyState, LoadingState, Modal, RiskBadge } from '../components/ui';
import { api } from '../lib/api';
import type { Student } from '../types';

export function StudentsPage({
  students,
  loading,
  onRefresh,
  notify,
}: {
  students: Student[];
  loading: boolean;
  onRefresh: () => void;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [query, setQuery] = useState('');
  const [sortBy, setSortBy] = useState<'id' | 'name' | 'pct'>('id');
  const [modalOpen, setModalOpen] = useState(false);
  const [editing, setEditing] = useState<Student | null>(null);
  const [deleteTarget, setDeleteTarget] = useState<Student | null>(null);
  const [submitting, setSubmitting] = useState(false);

  const [form, setForm] = useState({
    id: '',
    name: '',
    department: 'CSE',
    year: 2,
    semester: 4,
    section: 'A',
    email: '',
  });

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    const list = q
      ? students.filter(
          (s) =>
            s.id.toLowerCase().includes(q) ||
            s.name.toLowerCase().includes(q) ||
            s.department.toLowerCase().includes(q)
        )
      : [...students];

    list.sort((a, b) => {
      if (sortBy === 'name') return a.name.localeCompare(b.name);
      if (sortBy === 'pct') return b.overallPct - a.overallPct;
      return a.id.localeCompare(b.id);
    });
    return list;
  }, [students, query, sortBy]);

  const openCreate = () => {
    setEditing(null);
    setForm({ id: '', name: '', department: 'CSE', year: 2, semester: 4, section: 'A', email: '' });
    setModalOpen(true);
  };

  const openEdit = (st: Student) => {
    setEditing(st);
    setForm({
      id: st.id,
      name: st.name,
      department: st.department,
      year: st.year,
      semester: st.semester,
      section: st.section,
      email: st.email,
    });
    setModalOpen(true);
  };

  const handleSubmit = async (e: React.FormEvent) => {
    e.preventDefault();
    setSubmitting(true);
    try {
      if (editing) {
        await api.updateStudent(editing.id, {
          name: form.name,
          department: form.department,
          year: Number(form.year),
          semester: Number(form.semester),
          section: form.section,
          email: form.email,
        });
        notify('success', `Updated student ${editing.id}.`);
      } else {
        await api.createStudent({
          ...form,
          year: Number(form.year),
          semester: Number(form.semester),
        });
        notify('success', `Registered student ${form.id.toUpperCase()}.`);
      }
      setModalOpen(false);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Operation failed.');
    } finally {
      setSubmitting(false);
    }
  };

  const handleDelete = async () => {
    if (!deleteTarget) return;
    try {
      await api.deleteStudent(deleteTarget.id);
      notify('success', `Deleted ${deleteTarget.id} and associated records (backup created).`);
      setDeleteTarget(null);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Delete failed.');
    }
  };

  if (loading && students.length === 0) return <LoadingState />;

  return (
    <div className="space-y-4">
      <div className="flex flex-col sm:flex-row sm:items-center justify-between gap-3">
        <div className="flex flex-1 items-center gap-2.5">
          <div className="relative flex-1 max-w-sm">
            <Search className="w-4 h-4 text-slate-400 absolute left-3 top-1/2 -translate-y-1/2" />
            <input
              type="text"
              value={query}
              onChange={(e) => setQuery(e.target.value)}
              placeholder="Search by ID, name, or department..."
              className="w-full pl-9 pr-3 py-2 text-sm bg-white border border-slate-300 rounded-md focus:outline-none focus:ring-2 focus:ring-indigo-500"
            />
          </div>
          <select
            value={sortBy}
            onChange={(e) => setSortBy(e.target.value as 'id' | 'name' | 'pct')}
            className="px-3 py-2 text-sm bg-white border border-slate-300 rounded-md focus:outline-none focus:ring-2 focus:ring-indigo-500"
          >
            <option value="id">Sort: Student ID</option>
            <option value="name">Sort: Name (A-Z)</option>
            <option value="pct">Sort: Attendance %</option>
          </select>
        </div>
        <button
          onClick={openCreate}
          className="inline-flex items-center gap-1.5 px-3.5 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
        >
          <Plus className="w-4 h-4" />
          Register Student
        </button>
      </div>

      <Card>
        {filtered.length === 0 ? (
          <EmptyState
            icon={<Users className="w-5 h-5" />}
            title="No students found"
            description={query ? 'Try a different search term.' : 'Register your first student to get started.'}
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">Student ID</th>
                  <th className="px-4 py-3 font-medium">Name</th>
                  <th className="px-4 py-3 font-medium">Dept</th>
                  <th className="px-4 py-3 font-medium">Yr / Sem / Sec</th>
                  <th className="px-4 py-3 font-medium">Email</th>
                  <th className="px-4 py-3 font-medium text-right">Overall %</th>
                  <th className="px-4 py-3 font-medium">Risk</th>
                  <th className="px-4 py-3 font-medium text-right">Actions</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {filtered.map((s) => (
                  <tr key={s.id} className="hover:bg-slate-50/70">
                    <td className="px-4 py-3 font-mono text-xs font-semibold text-slate-900">{s.id}</td>
                    <td className="px-4 py-3 font-medium text-slate-900">{s.name}</td>
                    <td className="px-4 py-3 text-slate-600">{s.department}</td>
                    <td className="px-4 py-3 text-slate-600">
                      Y{s.year} &middot; S{s.semester} &middot; {s.section}
                    </td>
                    <td className="px-4 py-3 text-slate-500">{s.email}</td>
                    <td className="px-4 py-3 text-right font-medium text-slate-900">
                      {s.hasData ? `${s.overallPct.toFixed(2)}%` : 'N/A'}
                    </td>
                    <td className="px-4 py-3">
                      <RiskBadge level={s.riskLevel} />
                    </td>
                    <td className="px-4 py-3 text-right">
                      <div className="inline-flex items-center gap-1">
                        <button
                          onClick={() => openEdit(s)}
                          className="p-1.5 text-slate-500 hover:text-indigo-600 rounded hover:bg-indigo-50"
                          title="Edit student"
                        >
                          <Edit2 className="w-4 h-4" />
                        </button>
                        <button
                          onClick={() => setDeleteTarget(s)}
                          className="p-1.5 text-slate-500 hover:text-rose-600 rounded hover:bg-rose-50"
                          title="Delete student"
                        >
                          <Trash2 className="w-4 h-4" />
                        </button>
                      </div>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>

      <Modal
        open={modalOpen}
        onClose={() => setModalOpen(false)}
        title={editing ? `Edit Student (${editing.id})` : 'Register New Student'}
      >
        <form onSubmit={handleSubmit} className="space-y-3.5">
          {!editing && (
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Student ID</label>
              <input
                required
                value={form.id}
                onChange={(e) => setForm({ ...form, id: e.target.value })}
                placeholder="CS2405"
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
          )}
          <div>
            <label className="block text-xs font-medium text-slate-700 mb-1">Full Name</label>
            <input
              required
              value={form.name}
              onChange={(e) => setForm({ ...form, name: e.target.value })}
              className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
            />
          </div>
          <div className="grid grid-cols-2 gap-3">
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Department</label>
              <input
                required
                value={form.department}
                onChange={(e) => setForm({ ...form, department: e.target.value })}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Section</label>
              <input
                required
                value={form.section}
                onChange={(e) => setForm({ ...form, section: e.target.value })}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
          </div>
          <div className="grid grid-cols-2 gap-3">
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Year (1-6)</label>
              <input
                type="number"
                min={1}
                max={6}
                required
                value={form.year}
                onChange={(e) => setForm({ ...form, year: Number(e.target.value) })}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Semester (1-12)</label>
              <input
                type="number"
                min={1}
                max={12}
                required
                value={form.semester}
                onChange={(e) => setForm({ ...form, semester: Number(e.target.value) })}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
          </div>
          <div>
            <label className="block text-xs font-medium text-slate-700 mb-1">Email</label>
            <input
              type="email"
              required
              value={form.email}
              onChange={(e) => setForm({ ...form, email: e.target.value })}
              placeholder="name@campus.edu"
              className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
            />
          </div>
          <div className="flex justify-end gap-2 pt-2">
            <button
              type="button"
              onClick={() => setModalOpen(false)}
              className="px-3.5 py-2 text-sm font-medium text-slate-700 border border-slate-300 rounded-md hover:bg-slate-50"
            >
              Cancel
            </button>
            <button
              type="submit"
              disabled={submitting}
              className="px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700 disabled:opacity-50"
            >
              {submitting ? 'Saving...' : editing ? 'Save Changes' : 'Register'}
            </button>
          </div>
        </form>
      </Modal>

      <ConfirmDialog
        open={!!deleteTarget}
        title="Delete Student Record"
        message={
          deleteTarget
            ? `Delete ${deleteTarget.name} (${deleteTarget.id})? All enrollments and attendance records for this student will also be removed.`
            : ''
        }
        confirmLabel="Delete Student"
        onConfirm={handleDelete}
        onCancel={() => setDeleteTarget(null)}
      />
    </div>
  );
}

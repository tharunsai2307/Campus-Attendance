import React, { useEffect, useState } from 'react';
import { BookOpen, Edit2, Plus, Trash2, UserPlus, Users } from 'lucide-react';
import { Card, ConfirmDialog, EmptyState, LoadingState, Modal } from '../components/ui';
import { api } from '../lib/api';
import type { EnrolledStudent, Student, Subject } from '../types';

export function SubjectsPage({
  subjects,
  students,
  loading,
  readOnly = false,
  onRefresh,
  notify,
}: {
  subjects: Subject[];
  students: Student[];
  loading: boolean;
  readOnly?: boolean;
  onRefresh: () => void;
  notify: (type: 'success' | 'error' | 'info' | 'warning', msg: string) => void;
}) {
  const [facultyList, setFacultyList] = useState<Array<{ username: string; fullName: string }>>([]);

  useEffect(() => {
    if (!readOnly) {
      api.getFacultyList().then(setFacultyList).catch(() => {});
    }
  }, [readOnly]);
  const [modalOpen, setModalOpen] = useState(false);
  const [editing, setEditing] = useState<Subject | null>(null);
  const [deleteTarget, setDeleteTarget] = useState<Subject | null>(null);

  const [enrollSubject, setEnrollSubject] = useState<Subject | null>(null);
  const [enrolledList, setEnrolledList] = useState<EnrolledStudent[]>([]);
  const [enrollMode, setEnrollMode] = useState<'student' | 'group'>('student');
  const [selectedStudentId, setSelectedStudentId] = useState('');
  const [groupDept, setGroupDept] = useState('ALL');
  const [groupSec, setGroupSec] = useState('');

  const [form, setForm] = useState({
    code: '',
    name: '',
    faculty: '',
    semester: 4,
    totalPlannedClasses: 40,
    maxSeats: 60,
    isFloated: true,
  });

  const openCreate = () => {
    setEditing(null);
    setForm({
      code: '',
      name: '',
      faculty: '',
      semester: 4,
      totalPlannedClasses: 40,
      maxSeats: 60,
      isFloated: true,
    });
    setModalOpen(true);
  };

  const openEdit = (sub: Subject) => {
    setEditing(sub);
    setForm({
      code: sub.code,
      name: sub.name,
      faculty: sub.faculty,
      semester: sub.semester,
      totalPlannedClasses: sub.totalPlannedClasses,
      maxSeats: sub.maxSeats ?? 60,
      isFloated: sub.isFloated ?? true,
    });
    setModalOpen(true);
  };

  const openEnrollments = async (sub: Subject) => {
    setEnrollSubject(sub);
    setSelectedStudentId(students[0]?.id || '');
    try {
      const list = await api.getSubjectEnrollments(sub.code);
      setEnrolledList(list);
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to load enrollments.');
    }
  };

  const handleSaveSubject = async (e: React.FormEvent) => {
    e.preventDefault();
    try {
      if (editing) {
        await api.updateSubject(editing.code, {
          name: form.name,
          faculty: form.faculty,
          semester: Number(form.semester),
          totalPlannedClasses: Number(form.totalPlannedClasses),
          maxSeats: Number(form.maxSeats),
          isFloated: form.isFloated,
        });
        notify('success', `Updated subject ${editing.code}.`);
      } else {
        const res = await api.createSubject({
          ...form,
          semester: Number(form.semester),
          totalPlannedClasses: Number(form.totalPlannedClasses),
          maxSeats: Number(form.maxSeats),
          isFloated: form.isFloated,
        });
        notify('success', res.message);
      }
      setModalOpen(false);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Failed to save subject.');
    }
  };

  const handleAssign = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!enrollSubject) return;
    try {
      const res = await api.assignEnrollment({
        mode: enrollMode,
        subjectCode: enrollSubject.code,
        studentId: enrollMode === 'student' ? selectedStudentId : undefined,
        department: enrollMode === 'group' ? groupDept : undefined,
        section: enrollMode === 'group' ? groupSec : undefined,
      });
      notify(
        'success',
        res.added !== undefined
          ? `Assigned ${res.added} student(s) (${res.skipped ?? 0} already enrolled).`
          : res.message
      );
      const list = await api.getSubjectEnrollments(enrollSubject.code);
      setEnrolledList(list);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Assignment failed.');
    }
  };

  const handleUnassign = async (studentId: string) => {
    if (!enrollSubject) return;
    try {
      await api.unassignEnrollment(studentId, enrollSubject.code);
      notify('success', `Unassigned ${studentId} from ${enrollSubject.code}.`);
      const list = await api.getSubjectEnrollments(enrollSubject.code);
      setEnrolledList(list);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Unassign failed.');
    }
  };

  const handleDeleteSubject = async () => {
    if (!deleteTarget) return;
    try {
      await api.deleteSubject(deleteTarget.code);
      notify('success', `Removed subject ${deleteTarget.code}.`);
      setDeleteTarget(null);
      onRefresh();
    } catch (err) {
      notify('error', err instanceof Error ? err.message : 'Delete failed.');
    }
  };

  if (loading && subjects.length === 0) return <LoadingState />;

  return (
    <div className="space-y-4">
      <div className="flex items-center justify-between">
        <p className="text-sm text-slate-500">
          {readOnly
            ? 'Subjects assigned to you and their enrolled students.'
            : 'Manage subjects, assign faculty, and float courses for student selection.'}
        </p>
        {!readOnly && (
          <button
            onClick={openCreate}
            className="inline-flex items-center gap-1.5 px-3.5 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
          >
            <Plus className="w-4 h-4" />
            Add Subject
          </button>
        )}
      </div>

      <Card>
        {subjects.length === 0 ? (
          <EmptyState
            icon={<BookOpen className="w-5 h-5" />}
            title="No subjects configured"
            description="Add a subject to begin enrolling students and recording attendance."
          />
        ) : (
          <div className="overflow-x-auto">
            <table className="w-full text-sm text-left">
              <thead className="bg-slate-50 border-b border-slate-200 text-xs uppercase text-slate-500">
                <tr>
                  <th className="px-4 py-3 font-medium">Code</th>
                  <th className="px-4 py-3 font-medium">Subject Name</th>
                  <th className="px-4 py-3 font-medium">Faculty</th>
                  <th className="px-4 py-3 font-medium">Semester</th>
                  <th className="px-4 py-3 font-medium text-right">Planned</th>
                  <th className="px-4 py-3 font-medium text-right">Seats</th>
                  <th className="px-4 py-3 font-medium">Registration</th>
                  <th className="px-4 py-3 font-medium text-right">Actions</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100">
                {subjects.map((sub) => (
                  <tr key={sub.code} className="hover:bg-slate-50/70">
                    <td className="px-4 py-3 font-mono text-xs font-semibold text-slate-900">{sub.code}</td>
                    <td className="px-4 py-3 font-medium text-slate-900">{sub.name}</td>
                    <td className="px-4 py-3 text-slate-600">{sub.faculty}</td>
                    <td className="px-4 py-3 text-slate-600">Sem {sub.semester}</td>
                    <td className="px-4 py-3 text-right text-slate-700">{sub.totalPlannedClasses}</td>
                    <td className="px-4 py-3 text-right font-medium text-slate-900">
                      {sub.enrolledCount} / {sub.maxSeats ?? 60}
                    </td>
                    <td className="px-4 py-3">
                      <button
                        type="button"
                        disabled={readOnly}
                        onClick={async () => {
                          if (readOnly) return;
                          await api.updateSubject(sub.code, { isFloated: !sub.isFloated });
                          notify(
                            'info',
                            `${sub.code} ${!sub.isFloated ? 'floated to students' : 'closed for registration'}.`
                          );
                          onRefresh();
                        }}
                        className={`px-2 py-0.5 text-xs font-medium rounded border disabled:cursor-default ${
                          sub.isFloated
                            ? 'bg-emerald-50 text-emerald-700 border-emerald-200'
                            : 'bg-slate-100 text-slate-600 border-slate-200'
                        }`}
                      >
                        {sub.isFloated ? 'Floated (Open)' : 'Closed'}
                      </button>
                    </td>
                    <td className="px-4 py-3 text-right">
                      <div className="inline-flex items-center gap-1">
                        <button
                          onClick={() => openEnrollments(sub)}
                          className="inline-flex items-center gap-1 px-2.5 py-1 text-xs font-medium text-indigo-700 bg-indigo-50 hover:bg-indigo-100 rounded"
                        >
                          <Users className="w-3.5 h-3.5" />
                          Enrollments
                        </button>
                        {!readOnly && (
                          <>
                            <button
                              onClick={() => openEdit(sub)}
                              className="p-1.5 text-slate-500 hover:text-indigo-600 rounded hover:bg-indigo-50"
                              title="Edit subject"
                            >
                              <Edit2 className="w-4 h-4" />
                            </button>
                            <button
                              onClick={() => setDeleteTarget(sub)}
                              className="p-1.5 text-slate-500 hover:text-rose-600 rounded hover:bg-rose-50"
                              title="Delete subject"
                            >
                              <Trash2 className="w-4 h-4" />
                            </button>
                          </>
                        )}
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
        title={editing ? `Edit Subject (${editing.code})` : 'Add New Subject'}
      >
        <form onSubmit={handleSaveSubject} className="space-y-3.5">
          {!editing && (
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Subject Code</label>
              <input
                required
                value={form.code}
                onChange={(e) => setForm({ ...form, code: e.target.value })}
                placeholder="CS403"
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
          )}
          <div>
            <label className="block text-xs font-medium text-slate-700 mb-1">Subject Name</label>
            <input
              required
              value={form.name}
              onChange={(e) => setForm({ ...form, name: e.target.value })}
              className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
            />
          </div>
          <div>
            <label className="block text-xs font-medium text-slate-700 mb-1">
              Assign Faculty (Name or Faculty ID)
            </label>
            <input
              required
              list="faculty-options"
              value={form.faculty}
              onChange={(e) => setForm({ ...form, faculty: e.target.value })}
              placeholder="Select or type faculty name (e.g., Dr. Faculty Demo)"
              className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
            />
            <datalist id="faculty-options">
              {facultyList.map((f) => (
                <option key={f.username} value={f.fullName}>
                  {f.username}
                </option>
              ))}
            </datalist>
          </div>
          <div className="grid grid-cols-3 gap-3">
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
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Planned Classes</label>
              <input
                type="number"
                min={1}
                max={300}
                required
                value={form.totalPlannedClasses}
                onChange={(e) => setForm({ ...form, totalPlannedClasses: Number(e.target.value) })}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
            <div>
              <label className="block text-xs font-medium text-slate-700 mb-1">Max Seats</label>
              <input
                type="number"
                min={1}
                max={500}
                required
                value={form.maxSeats}
                onChange={(e) => setForm({ ...form, maxSeats: Number(e.target.value) })}
                className="w-full px-3 py-2 text-sm border border-slate-300 rounded-md"
              />
            </div>
          </div>
          <label className="flex items-center gap-2 text-sm text-slate-700 pt-1">
            <input
              type="checkbox"
              checked={form.isFloated}
              onChange={(e) => setForm({ ...form, isFloated: e.target.checked })}
              className="rounded border-slate-300 text-indigo-600 focus:ring-indigo-500"
            />
            <span>Float subject to all eligible students for course selection</span>
          </label>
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
              className="px-4 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
            >
              {editing ? 'Save Changes' : 'Add Subject'}
            </button>
          </div>
        </form>
      </Modal>

      <Modal
        open={!!enrollSubject}
        onClose={() => setEnrollSubject(null)}
        title={enrollSubject ? `Enrollments: ${enrollSubject.code} (${enrollSubject.name})` : ''}
        maxWidth="max-w-2xl"
      >
        {enrollSubject && (
          <div className="space-y-5">
            <form onSubmit={handleAssign} className="p-3.5 bg-slate-50 border border-slate-200 rounded-md space-y-3">
              <div className="flex items-center gap-3 text-xs font-medium">
                <button
                  type="button"
                  onClick={() => setEnrollMode('student')}
                  className={`px-2.5 py-1 rounded ${
                    enrollMode === 'student' ? 'bg-indigo-600 text-white' : 'bg-white text-slate-700 border border-slate-300'
                  }`}
                >
                  Single Student
                </button>
                <button
                  type="button"
                  onClick={() => setEnrollMode('group')}
                  className={`px-2.5 py-1 rounded ${
                    enrollMode === 'group' ? 'bg-indigo-600 text-white' : 'bg-white text-slate-700 border border-slate-300'
                  }`}
                >
                  Group (Sem {enrollSubject.semester})
                </button>
              </div>

              {enrollMode === 'student' ? (
                <div className="flex gap-2">
                  <select
                    value={selectedStudentId}
                    onChange={(e) => setSelectedStudentId(e.target.value)}
                    className="flex-1 px-3 py-2 text-sm bg-white border border-slate-300 rounded-md"
                  >
                    {students.map((st) => (
                      <option key={st.id} value={st.id}>
                        {st.id} - {st.name} ({st.department}, Sem {st.semester})
                      </option>
                    ))}
                  </select>
                  <button
                    type="submit"
                    className="inline-flex items-center gap-1.5 px-3.5 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
                  >
                    <UserPlus className="w-4 h-4" />
                    Assign
                  </button>
                </div>
              ) : (
                <div className="flex flex-wrap gap-2">
                  <input
                    value={groupDept}
                    onChange={(e) => setGroupDept(e.target.value)}
                    placeholder="Dept (e.g. CSE or ALL)"
                    className="flex-1 min-w-[140px] px-3 py-2 text-sm bg-white border border-slate-300 rounded-md"
                  />
                  <input
                    value={groupSec}
                    onChange={(e) => setGroupSec(e.target.value)}
                    placeholder="Section (optional)"
                    className="w-36 px-3 py-2 text-sm bg-white border border-slate-300 rounded-md"
                  />
                  <button
                    type="submit"
                    className="px-3.5 py-2 text-sm font-medium bg-indigo-600 text-white rounded-md hover:bg-indigo-700"
                  >
                    Assign Group
                  </button>
                </div>
              )}
            </form>

            <div>
              <h4 className="text-xs font-semibold uppercase text-slate-500 mb-2">
                Enrolled Students ({enrolledList.length})
              </h4>
              {enrolledList.length === 0 ? (
                <p className="text-sm text-slate-500">No students enrolled yet.</p>
              ) : (
                <div className="border border-slate-200 rounded-md divide-y divide-slate-100 max-h-60 overflow-y-auto">
                  {enrolledList.map((e) => (
                    <div key={e.studentId} className="px-3 py-2 flex items-center justify-between text-sm">
                      <div>
                        <span className="font-mono text-xs font-semibold text-slate-900 mr-2">
                          {e.studentId}
                        </span>
                        <span className="text-slate-800">{e.studentName}</span>
                        <span className="text-xs text-slate-500 ml-2">
                          ({e.department} &middot; Sec {e.section})
                        </span>
                      </div>
                      <button
                        onClick={() => handleUnassign(e.studentId)}
                        className="text-xs text-rose-600 hover:underline"
                      >
                        Unassign
                      </button>
                    </div>
                  ))}
                </div>
              )}
            </div>
          </div>
        )}
      </Modal>

      <ConfirmDialog
        open={!!deleteTarget}
        title="Remove Subject"
        message={
          deleteTarget
            ? `Remove ${deleteTarget.code} (${deleteTarget.name})? All associated enrollments and attendance records will be deleted.`
            : ''
        }
        confirmLabel="Remove Subject"
        onConfirm={handleDeleteSubject}
        onCancel={() => setDeleteTarget(null)}
      />
    </div>
  );
}

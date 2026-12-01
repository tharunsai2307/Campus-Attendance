import {
  collection,
  deleteDoc,
  doc,
  getDoc,
  getDocFromCache,
  getDocs,
  getDocsFromCache,
  query,
  runTransaction,
  setDoc,
  updateDoc,
  where,
  writeBatch,
  type DocumentData,
  type DocumentReference,
  type Query,
} from 'firebase/firestore';
import { db } from './firebase';
import type {
  AnalyticsPayload,
  AttendanceRecord,
  AuthUser,
  EligibilityRecord,
  EnrolledStudent,
  ODRequest,
  ODRequestStatus,
  RecoverySimulationResponse,
  RiskLevel,
  Student,
  Subject,
  SystemSettings,
  UserRole,
} from '../types';

const TOKEN_KEY = 'campus_auth_token';
const USER_KEY = 'campus_auth_user';

function withTimeout<T>(promise: Promise<T>, ms = 3000): Promise<T> {
  return Promise.race([
    promise,
    new Promise<T>((_, reject) =>
      setTimeout(() => reject(new Error('firestore-timeout')), ms)
    ),
  ]);
}

async function safeGetDoc(ref: DocumentReference<DocumentData>) {
  try {
    return await withTimeout(getDoc(ref));
  } catch {
    try {
      return await getDocFromCache(ref);
    } catch {
      return { exists: () => false, data: () => undefined } as unknown as Awaited<
        ReturnType<typeof getDoc>
      >;
    }
  }
}

async function safeGetDocs(q: Query<DocumentData>) {
  try {
    return await withTimeout(getDocs(q));
  } catch {
    try {
      return await getDocsFromCache(q);
    } catch {
      return {
        empty: true,
        docs: [],
        forEach: () => {},
      } as unknown as Awaited<ReturnType<typeof getDocs>>;
    }
  }
}

async function safeSetDoc(ref: DocumentReference<DocumentData>, data: DocumentData) {
  try {
    await withTimeout(setDoc(ref, data), 2500);
  } catch {
    /* Queued in Firestore persistentLocalCache when offline */
  }
}

export function getStoredToken(): string | null {
  return localStorage.getItem(TOKEN_KEY);
}

export function setStoredToken(token: string | null): void {
  if (token) localStorage.setItem(TOKEN_KEY, token);
  else {
    localStorage.removeItem(TOKEN_KEY);
    localStorage.removeItem(USER_KEY);
  }
}

function saveSessionUser(user: AuthUser): void {
  localStorage.setItem(TOKEN_KEY, user.token);
  localStorage.setItem(USER_KEY, JSON.stringify(user));
}

function getSessionUser(): AuthUser | null {
  const raw = localStorage.getItem(USER_KEY);
  if (!raw) return null;
  try {
    return JSON.parse(raw) as AuthUser;
  } catch {
    return null;
  }
}

function hashPassword(username: string, password: string): string {
  const input = `CAMPUS_ATT_2026:${username.toLowerCase()}:${password}`;
  let h1 = 2166136261;
  let h2 = 0x9e3779b9;
  for (let i = 0; i < input.length; i++) {
    const c = input.charCodeAt(i);
    h1 = Math.imul(h1 ^ c, 16777619);
    h2 = Math.imul(h2 ^ c, 2246822519);
  }
  return `${(h1 >>> 0).toString(16).padStart(8, '0')}${(h2 >>> 0).toString(16).padStart(8, '0')}`;
}

const DEFAULT_SETTINGS: SystemSettings = {
  minAttendancePct: 75.0,
  safeMarginPct: 10.0,
  warningBelowMarginPct: 5.0,
  odPolicy: 0,
  odPolicyLabel: 'Count On-Duty as Present',
  defaultPlannedClasses: 40,
  useColors: true,
};

function odPolicyLabel(policy: 0 | 1 | 2): string {
  if (policy === 0) return 'Count On-Duty as Present';
  if (policy === 1) return 'Exclude On-Duty from Total Conducted';
  return 'Count On-Duty as Absent (Strict)';
}

function statusLabel(status: 0 | 1 | 2): 'Present' | 'Absent' | 'On-Duty' {
  if (status === 0) return 'Present';
  if (status === 1) return 'Absent';
  return 'On-Duty';
}

function calcClassesNeeded(attended: number, conducted: number, thresholdPct: number): number {
  if (thresholdPct <= 0) return 0;
  if (conducted === 0) return 1;
  const current = (100 * attended) / conducted;
  if (current + 1e-9 >= thresholdPct) return 0;
  if (thresholdPct >= 100) return attended === conducted ? 0 : -1;
  const t = thresholdPct / 100;
  let k = Math.max(1, Math.ceil((t * conducted - attended) / (1 - t)));
  while (k > 0 && (100 * (attended + k - 1)) / (conducted + k - 1) + 1e-9 >= thresholdPct) k--;
  while ((100 * (attended + k)) / (conducted + k) + 1e-9 < thresholdPct) k++;
  return k;
}

function calcSafeSkips(attended: number, conducted: number, thresholdPct: number): number {
  if (conducted === 0 || thresholdPct <= 0) return 0;
  if ((100 * attended) / conducted + 1e-9 < thresholdPct) return 0;
  const t = thresholdPct / 100;
  let s = Math.max(0, Math.floor(attended / t - conducted));
  while ((100 * attended) / (conducted + s + 1) + 1e-9 >= thresholdPct) s++;
  while (s > 0 && (100 * attended) / (conducted + s) + 1e-9 < thresholdPct) s--;
  return s;
}

function computeSubjectEligibility(
  student: Student,
  subject: Subject,
  attRecords: AttendanceRecord[],
  settings: SystemSettings
): EligibilityRecord {
  let present = 0;
  let absent = 0;
  let onDuty = 0;
  for (const r of attRecords) {
    if (r.studentId === student.id && r.subjectCode === subject.code) {
      if (r.status === 0) present++;
      else if (r.status === 1) absent++;
      else if (r.status === 2) onDuty++;
    }
  }
  const totalRecords = present + absent + onDuty;
  const planned = subject.totalPlannedClasses;
  const remaining = Math.max(0, planned - totalRecords);

  let attended = present + onDuty;
  let conducted = totalRecords;
  if (settings.odPolicy === 1) {
    attended = present;
    conducted = present + absent;
  } else if (settings.odPolicy === 2) {
    attended = present;
    conducted = totalRecords;
  }

  const thr = settings.minAttendancePct;
  const safeM = settings.safeMarginPct;
  const warnM = settings.warningBelowMarginPct;

  if (conducted === 0) {
    const recoverable = remaining > 0 || thr <= 0;
    return {
      studentId: student.id,
      studentName: student.name,
      department: student.department,
      semester: student.semester,
      section: student.section,
      subjectCode: subject.code,
      subjectName: subject.name,
      present,
      absent,
      onDuty,
      attended,
      conducted,
      planned,
      remaining,
      currentPct: 0,
      maxPossiblePct: remaining > 0 ? 100 : 0,
      classesNeeded: 0,
      safeSkipsLeft: 0,
      hasData: false,
      isEligible: true,
      isRecoverable: recoverable,
      riskLevel: recoverable ? 'SAFE' : 'INELIGIBLE',
      explanation: `No conducted classes recorded yet (${remaining} planned remaining).`,
    };
  }

  const currentPct = (100 * attended) / conducted;
  const maxCond = conducted + remaining;
  const maxPossiblePct = maxCond > 0 ? (100 * (attended + remaining)) / maxCond : 0;
  const isEligible = currentPct + 1e-9 >= thr;
  const isRecoverable = maxPossiblePct + 1e-9 >= thr;
  const classesNeeded = calcClassesNeeded(attended, conducted, thr);
  const safeSkipsLeft = calcSafeSkips(attended, conducted, thr);

  let riskLevel: RiskLevel = 'SAFE';
  let explanation = '';
  if (!isRecoverable) {
    riskLevel = 'INELIGIBLE';
    explanation = `Ineligible: max achievable with ${remaining} remaining class(es) is ${maxPossiblePct.toFixed(2)}% (< ${thr.toFixed(1)}%).`;
  } else if (currentPct + 1e-9 >= thr + safeM) {
    riskLevel = 'SAFE';
    explanation = `Eligible (Safe): comfortably above ${thr.toFixed(1)}%; can miss up to ${safeSkipsLeft} class(es).`;
  } else if (currentPct + 1e-9 >= thr - warnM) {
    riskLevel = 'WARNING';
    explanation = isEligible
      ? `At Risk (Borderline): eligible now, can miss at most ${safeSkipsLeft} class(es).`
      : `At Risk (Recoverable): need ${classesNeeded} consecutive class(es) (${remaining} remaining).`;
  } else {
    riskLevel = 'CRITICAL';
    explanation = `Critical (Recoverable): need ${classesNeeded} consecutive class(es) out of ${remaining} remaining.`;
  }

  return {
    studentId: student.id,
    studentName: student.name,
    department: student.department,
    semester: student.semester,
    section: student.section,
    subjectCode: subject.code,
    subjectName: subject.name,
    present,
    absent,
    onDuty,
    attended,
    conducted,
    planned,
    remaining,
    currentPct: Number(currentPct.toFixed(2)),
    maxPossiblePct: Number(maxPossiblePct.toFixed(2)),
    classesNeeded,
    safeSkipsLeft,
    hasData: true,
    isEligible,
    isRecoverable,
    riskLevel,
    explanation,
  };
}

interface RawStudent {
  id: string;
  name: string;
  department: string;
  year: number;
  semester: number;
  section: string;
  email: string;
}

interface RawEnrollment {
  studentId: string;
  subjectCode: string;
}

interface RawUser {
  username: string;
  fullName: string;
  passwordHash: string;
  role: UserRole;
  studentId: string;
}

async function fetchCoreCollections() {
  const [stSnap, subSnap, enrSnap, attSnap, setSnap] = await Promise.all([
    safeGetDocs(collection(db, 'students')),
    safeGetDocs(collection(db, 'subjects')),
    safeGetDocs(collection(db, 'enrollments')),
    safeGetDocs(collection(db, 'attendance')),
    safeGetDoc(doc(db, 'settings', 'institutional')),
  ]);

  const rawStudents = stSnap.docs.map((d) => d.data() as RawStudent);
  const subjects = subSnap.docs.map((d) => d.data() as Subject);
  const enrollments = enrSnap.docs.map((d) => d.data() as RawEnrollment);
  const attendance = attSnap.docs
    .map((d) => d.data() as AttendanceRecord)
    .sort((a, b) => b.id - a.id);

  const settings: SystemSettings = setSnap.exists()
    ? { ...DEFAULT_SETTINGS, ...(setSnap.data() as Partial<SystemSettings>) }
    : DEFAULT_SETTINGS;
  settings.odPolicyLabel = odPolicyLabel(settings.odPolicy);

  return { rawStudents, subjects, enrollments, attendance, settings };
}

function buildStudentWithStats(
  raw: RawStudent,
  subjects: Subject[],
  enrollments: RawEnrollment[],
  attendance: AttendanceRecord[],
  settings: SystemSettings
): Student {
  const subMap = new Map(subjects.map((s) => [s.code, s]));
  let totalAtt = 0;
  let totalCond = 0;
  let totalRem = 0;
  let enrolledCount = 0;

  for (const e of enrollments) {
    if (e.studentId !== raw.id) continue;
    const sub = subMap.get(e.subjectCode);
    if (!sub) continue;
    enrolledCount++;
    const se = computeSubjectEligibility(
      { ...raw, attended: 0, conducted: 0, remaining: 0, overallPct: 0, hasData: false, riskLevel: 'SAFE' },
      sub,
      attendance,
      settings
    );
    totalAtt += se.attended;
    totalCond += se.conducted;
    totalRem += se.remaining;
  }

  const hasData = enrolledCount > 0 && totalCond > 0;
  const overallPct = hasData ? Number(((100 * totalAtt) / totalCond).toFixed(2)) : 0;
  const maxPct =
    totalCond + totalRem > 0 ? (100 * (totalAtt + totalRem)) / (totalCond + totalRem) : 0;

  let riskLevel: RiskLevel = 'SAFE';
  if (hasData) {
    if (maxPct + 1e-9 < settings.minAttendancePct) riskLevel = 'INELIGIBLE';
    else if (overallPct + 1e-9 >= settings.minAttendancePct + settings.safeMarginPct) riskLevel = 'SAFE';
    else if (overallPct + 1e-9 >= settings.minAttendancePct - settings.warningBelowMarginPct)
      riskLevel = 'WARNING';
    else riskLevel = 'CRITICAL';
  }

  return {
    ...raw,
    attended: totalAtt,
    conducted: totalCond,
    remaining: totalRem,
    overallPct,
    hasData,
    riskLevel,
  };
}

function isFacultyAssignedToSubject(user: AuthUser | null, facultyField: string): boolean {
  if (!user || user.role !== 'FACULTY') return true;
  const f = facultyField.trim().toLowerCase();
  if (!f) return false;
  return (
    f === user.fullName.trim().toLowerCase() ||
    f === user.username.trim().toLowerCase()
  );
}

export const api = {
  getHealth: async () => ({
    status: 'ok',
    app: 'Campus Attendance and Eligibility Analyzer',
    version: '1.0.0 (Firebase Firestore)',
  }),

  login: async (payload: {
    username: string;
    password: string;
    expectedRole?: UserRole;
  }): Promise<AuthUser> => {
    const uname = payload.username.trim().toUpperCase();
    const userRef = doc(db, 'users', uname);
    const snap = await safeGetDoc(userRef);

    if (!snap.exists()) {
      if (uname === 'ADMIN' && payload.password === 'admin123') {
        const adminDoc: RawUser = {
          username: 'ADMIN',
          fullName: 'Campus Administrator',
          passwordHash: hashPassword('ADMIN', 'admin123'),
          role: 'ADMIN',
          studentId: '',
        };
        await safeSetDoc(userRef, adminDoc);
        const authUser: AuthUser = {
          token: `fb_${Date.now()}_${Math.random().toString(36).slice(2, 8)}`,
          username: adminDoc.username,
          fullName: adminDoc.fullName,
          role: 'ADMIN',
          studentId: '',
        };
        saveSessionUser(authUser);
        return authUser;
      }
      throw new Error('Invalid username or password.');
    }

    const u = snap.data() as RawUser;
    if (u.passwordHash !== hashPassword(u.username, payload.password)) {
      throw new Error('Invalid username or password.');
    }
    if (payload.expectedRole && u.role !== payload.expectedRole) {
      throw new Error(
        `This account is registered as ${u.role}. Please select the ${u.role} login tab.`
      );
    }

    const authUser: AuthUser = {
      token: `fb_${Date.now()}_${Math.random().toString(36).slice(2, 8)}`,
      username: u.username,
      fullName: u.fullName,
      role: u.role,
      studentId: u.studentId,
    };
    saveSessionUser(authUser);
    return authUser;
  },

  register: async (payload: {
    username: string;
    fullName?: string;
    password: string;
    role: UserRole;
    studentId?: string;
  }): Promise<AuthUser> => {
    const role = payload.role;
    let uname = payload.username.trim().toUpperCase();
    let sid = (payload.studentId || '').trim().toUpperCase();
    let fullName = (payload.fullName || '').trim();

    if (!uname || payload.password.length < 4) {
      throw new Error('Username and password (min 4 characters) are required.');
    }

    if (role === 'STUDENT') {
      sid = sid || uname;
      uname = sid;
      const stSnap = await safeGetDoc(doc(db, 'students', sid));
      if (!stSnap.exists()) {
        throw new Error(
          'Student ID not found. Ask an Administrator to register your student profile first.'
        );
      }
      const st = stSnap.data() as RawStudent;
      fullName = fullName || st.name;
    } else {
      fullName = fullName || uname;
    }

    const userRef = doc(db, 'users', uname);
    const existing = await safeGetDoc(userRef);
    if (existing.exists()) {
      throw new Error('An account with this username already exists.');
    }

    const newUser: RawUser = {
      username: uname,
      fullName,
      passwordHash: hashPassword(uname, payload.password),
      role,
      studentId: role === 'STUDENT' ? sid : '',
    };
    await safeSetDoc(userRef, newUser);

    const authUser: AuthUser = {
      token: `fb_${Date.now()}_${Math.random().toString(36).slice(2, 8)}`,
      username: newUser.username,
      fullName: newUser.fullName,
      role: newUser.role,
      studentId: newUser.studentId,
    };
    saveSessionUser(authUser);
    return authUser;
  },

  testLogin: async (role: UserRole): Promise<AuthUser> => {
    if (role === 'ADMIN') {
      const adminRef = doc(db, 'users', 'ADMIN');
      const snap = await safeGetDoc(adminRef);
      if (!snap.exists()) {
        await safeSetDoc(adminRef, {
          username: 'ADMIN',
          fullName: 'Campus Administrator',
          passwordHash: hashPassword('ADMIN', 'admin123'),
          role: 'ADMIN',
          studentId: '',
        } satisfies RawUser);
      }
      const authUser: AuthUser = {
        token: `fb_${Date.now()}_admin`,
        username: 'ADMIN',
        fullName: 'Campus Administrator',
        role: 'ADMIN',
        studentId: '',
      };
      saveSessionUser(authUser);
      return authUser;
    }

    if (role === 'FACULTY') {
      const facRef = doc(db, 'users', 'FAC001');
      const snap = await safeGetDoc(facRef);
      let fullName = 'Dr. Faculty Demo';
      if (!snap.exists()) {
        await safeSetDoc(facRef, {
          username: 'FAC001',
          fullName,
          passwordHash: hashPassword('FAC001', 'faculty123'),
          role: 'FACULTY',
          studentId: '',
        } satisfies RawUser);
      } else {
        fullName = (snap.data() as RawUser).fullName;
      }
      const authUser: AuthUser = {
        token: `fb_${Date.now()}_faculty`,
        username: 'FAC001',
        fullName,
        role: 'FACULTY',
        studentId: '',
      };
      saveSessionUser(authUser);
      return authUser;
    }

    // STUDENT test login: use first existing student or create STU001
    const stSnap = await safeGetDocs(collection(db, 'students'));
    let sid = 'STU001';
    let sname = 'Test Student';
    if (!stSnap.empty) {
      const firstSt = stSnap.docs[0].data() as RawStudent;
      sid = firstSt.id;
      sname = firstSt.name;
    } else {
      await safeSetDoc(doc(db, 'students', sid), {
        id: sid,
        name: sname,
        department: 'CSE',
        year: 1,
        semester: 1,
        section: 'A',
        email: 'student@campus.edu',
      } satisfies RawStudent);
    }

    const userRef = doc(db, 'users', sid);
    const uSnap = await safeGetDoc(userRef);
    if (!uSnap.exists()) {
      await safeSetDoc(userRef, {
        username: sid,
        fullName: sname,
        passwordHash: hashPassword(sid, 'student123'),
        role: 'STUDENT',
        studentId: sid,
      } satisfies RawUser);
    }

    const authUser: AuthUser = {
      token: `fb_${Date.now()}_student`,
      username: sid,
      fullName: sname,
      role: 'STUDENT',
      studentId: sid,
    };
    saveSessionUser(authUser);
    return authUser;
  },

  logout: async () => {
    setStoredToken(null);
    return { message: 'Logged out.' };
  },

  getMe: async () => {
    const user = getSessionUser();
    if (!user) throw new Error('Not authenticated.');
    return {
      username: user.username,
      fullName: user.fullName,
      role: user.role,
      studentId: user.studentId,
    };
  },

  getDashboard: async (): Promise<AnalyticsPayload> => {
    const { rawStudents, subjects, enrollments, attendance, settings } =
      await fetchCoreCollections();
    const students = rawStudents.map((r) =>
      buildStudentWithStats(r, subjects, enrollments, attendance, settings)
    );

    const overallRisk = { safe: 0, warning: 0, critical: 0, ineligible: 0 };
    const enrollmentRisk = { safe: 0, warning: 0, critical: 0, ineligible: 0 };
    const buckets = [0, 0, 0, 0, 0];
    let studentsWithData = 0;
    let eligibleStudents = 0;
    let sumPct = 0;
    let highestStudent: { id: string; name: string; pct: number } | null = null;
    let lowestStudent: { id: string; name: string; pct: number } | null = null;

    for (const s of students) {
      if (!s.hasData) continue;
      studentsWithData++;
      sumPct += s.overallPct;
      if (s.overallPct + 1e-9 >= settings.minAttendancePct) eligibleStudents++;
      if (s.riskLevel === 'SAFE') overallRisk.safe++;
      else if (s.riskLevel === 'WARNING') overallRisk.warning++;
      else if (s.riskLevel === 'CRITICAL') overallRisk.critical++;
      else overallRisk.ineligible++;

      if (s.overallPct >= 85) buckets[4]++;
      else if (s.overallPct >= 75) buckets[3]++;
      else if (s.overallPct >= 65) buckets[2]++;
      else if (s.overallPct >= 50) buckets[1]++;
      else buckets[0]++;

      if (!highestStudent || s.overallPct > highestStudent.pct) {
        highestStudent = { id: s.id, name: s.name, pct: s.overallPct };
      }
      if (!lowestStudent || s.overallPct < lowestStudent.pct) {
        lowestStudent = { id: s.id, name: s.name, pct: s.overallPct };
      }
    }

    const stMap = new Map(students.map((s) => [s.id, s]));
    const subMap = new Map(subjects.map((s) => [s.code, s]));

    for (const e of enrollments) {
      const st = stMap.get(e.studentId);
      const sub = subMap.get(e.subjectCode);
      if (!st || !sub) continue;
      const se = computeSubjectEligibility(st, sub, attendance, settings);
      if (se.riskLevel === 'SAFE') enrollmentRisk.safe++;
      else if (se.riskLevel === 'WARNING') enrollmentRisk.warning++;
      else if (se.riskLevel === 'CRITICAL') enrollmentRisk.critical++;
      else enrollmentRisk.ineligible++;
    }

    const subjectComparison = subjects.map((sub) => {
      let enrolled = 0;
      let withData = 0;
      let sSum = 0;
      let elig = 0;
      let atRisk = 0;
      for (const e of enrollments) {
        if (e.subjectCode !== sub.code) continue;
        const st = stMap.get(e.studentId);
        if (!st) continue;
        enrolled++;
        const se = computeSubjectEligibility(st, sub, attendance, settings);
        if (se.hasData) {
          withData++;
          sSum += se.currentPct;
          if (se.isEligible) elig++;
          if (se.riskLevel !== 'SAFE') atRisk++;
        }
      }
      return {
        code: sub.code,
        name: sub.name,
        faculty: sub.faculty,
        semester: sub.semester,
        enrolled,
        avgPct: withData > 0 ? Number((sSum / withData).toFixed(2)) : 0,
        eligible: elig,
        atRisk,
      };
    });

    const deptGroups = new Map<string, Student[]>();
    for (const st of students) {
      const list = deptGroups.get(st.department) || [];
      list.push(st);
      deptGroups.set(st.department, list);
    }
    const departmentStats = Array.from(deptGroups.entries()).map(([department, list]) => {
      let withData = 0;
      let dSum = 0;
      let elig = 0;
      for (const s of list) {
        if (s.hasData) {
          withData++;
          dSum += s.overallPct;
          if (s.overallPct + 1e-9 >= settings.minAttendancePct) elig++;
        }
      }
      return {
        department,
        students: list.length,
        avgPct: withData > 0 ? Number((dSum / withData).toFixed(2)) : 0,
        eligible: elig,
      };
    });

    return {
      overview: {
        totalStudents: students.length,
        totalSubjects: subjects.length,
        totalEnrollments: enrollments.length,
        totalAttendanceRecords: attendance.length,
        studentsWithData,
        eligibleStudents,
        campusAveragePct: studentsWithData > 0 ? Number((sumPct / studentsWithData).toFixed(2)) : 0,
        overallRisk,
        enrollmentRisk,
        highestStudent,
        lowestStudent,
      },
      subjectComparison,
      departmentStats,
      distribution: [
        { range: '<50%', count: buckets[0] },
        { range: '50-64%', count: buckets[1] },
        { range: '65-74%', count: buckets[2] },
        { range: '75-84%', count: buckets[3] },
        { range: '85-100%', count: buckets[4] },
      ],
      settings,
    };
  },

  getStudents: async (): Promise<Student[]> => {
    const user = getSessionUser();
    const { rawStudents, subjects, enrollments, attendance, settings } =
      await fetchCoreCollections();
    let filtered = rawStudents;
    if (user?.role === 'STUDENT') {
      filtered = rawStudents.filter((s) => s.id === user.studentId);
    } else if (user?.role === 'FACULTY') {
      const myCodes = new Set(
        subjects
          .filter((sub) => isFacultyAssignedToSubject(user, sub.faculty))
          .map((sub) => sub.code)
      );
      const myStudentIds = new Set(
        enrollments.filter((e) => myCodes.has(e.subjectCode)).map((e) => e.studentId)
      );
      filtered = rawStudents.filter((s) => myStudentIds.has(s.id));
    }
    return filtered.map((r) =>
      buildStudentWithStats(r, subjects, enrollments, attendance, settings)
    );
  },

  getFacultyList: async (): Promise<Array<{ username: string; fullName: string }>> => {
    const snap = await safeGetDocs(query(collection(db, 'users'), where('role', '==', 'FACULTY')));
    return snap.docs.map((d) => {
      const u = d.data() as RawUser;
      return { username: u.username, fullName: u.fullName };
    });
  },

  createStudent: async (payload: {
    id: string;
    name: string;
    department: string;
    year: number;
    semester: number;
    section: string;
    email: string;
  }) => {
    const id = payload.id.trim().toUpperCase();
    const ref = doc(db, 'students', id);
    if ((await getDoc(ref)).exists()) {
      throw new Error('A student with this ID already exists.');
    }
    await setDoc(ref, {
      id,
      name: payload.name.trim(),
      department: payload.department.trim().toUpperCase(),
      year: payload.year,
      semester: payload.semester,
      section: payload.section.trim().toUpperCase(),
      email: payload.email.trim(),
    } satisfies RawStudent);
    return { message: 'Student registered in Firebase.' };
  },

  updateStudent: async (id: string, payload: Partial<Student>) => {
    const ref = doc(db, 'students', id.toUpperCase());
    const updateData: Record<string, unknown> = {};
    if (payload.name !== undefined) updateData.name = payload.name.trim();
    if (payload.department !== undefined)
      updateData.department = payload.department.trim().toUpperCase();
    if (payload.year !== undefined) updateData.year = payload.year;
    if (payload.semester !== undefined) updateData.semester = payload.semester;
    if (payload.section !== undefined) updateData.section = payload.section.trim().toUpperCase();
    if (payload.email !== undefined) updateData.email = payload.email.trim();
    await updateDoc(ref, updateData);
    return { message: 'Student updated.' };
  },

  deleteStudent: async (id: string) => {
    const sid = id.toUpperCase();
    const batch = writeBatch(db);
    batch.delete(doc(db, 'students', sid));

    const [enrSnap, attSnap, odSnap] = await Promise.all([
      getDocs(query(collection(db, 'enrollments'), where('studentId', '==', sid))),
      getDocs(query(collection(db, 'attendance'), where('studentId', '==', sid))),
      getDocs(query(collection(db, 'odRequests'), where('studentId', '==', sid))),
    ]);
    enrSnap.forEach((d) => batch.delete(d.ref));
    attSnap.forEach((d) => batch.delete(d.ref));
    odSnap.forEach((d) => batch.delete(d.ref));
    await batch.commit();
    return { message: 'Student and related records deleted.' };
  },

  getSubjects: async (): Promise<Subject[]> => {
    const user = getSessionUser();
    const [subSnap, enrSnap] = await Promise.all([
      safeGetDocs(collection(db, 'subjects')),
      safeGetDocs(collection(db, 'enrollments')),
    ]);
    const counts = new Map<string, number>();
    enrSnap.forEach((d) => {
      const code = (d.data() as RawEnrollment).subjectCode;
      counts.set(code, (counts.get(code) || 0) + 1);
    });
    return subSnap.docs
      .map((d) => {
        const s = d.data() as Partial<Subject> & {
          code: string;
          name: string;
          faculty: string;
          semester: number;
          totalPlannedClasses: number;
        };
        return {
          ...s,
          enrolledCount: counts.get(s.code) || 0,
          maxSeats: s.maxSeats ?? 60,
          isFloated: s.isFloated ?? true,
        };
      })
      .filter((s) => (user?.role === 'FACULTY' ? isFacultyAssignedToSubject(user, s.faculty) : true));
  },

  createSubject: async (payload: {
    code: string;
    name: string;
    faculty: string;
    semester: number;
    totalPlannedClasses: number;
    maxSeats?: number;
    isFloated?: boolean;
  }) => {
    const code = payload.code.trim().toUpperCase();
    const ref = doc(db, 'subjects', code);
    if ((await getDoc(ref)).exists()) {
      throw new Error('Subject code already exists.');
    }
    const hasFaculty = payload.faculty.trim().length > 0;
    await setDoc(ref, {
      code,
      name: payload.name.trim(),
      faculty: payload.faculty.trim(),
      semester: payload.semester,
      totalPlannedClasses: payload.totalPlannedClasses,
      enrolledCount: 0,
      maxSeats: payload.maxSeats ?? 60,
      isFloated: payload.isFloated ?? hasFaculty,
    } satisfies Subject);
    return {
      message:
        (payload.isFloated ?? hasFaculty)
          ? 'Subject created and floated to all eligible students.'
          : 'Subject created in Firebase.',
    };
  },

  updateSubject: async (code: string, payload: Partial<Subject>) => {
    const ref = doc(db, 'subjects', code.toUpperCase());
    const updateData: Record<string, unknown> = {};
    if (payload.name !== undefined) updateData.name = payload.name.trim();
    if (payload.faculty !== undefined) updateData.faculty = payload.faculty.trim();
    if (payload.semester !== undefined) updateData.semester = payload.semester;
    if (payload.totalPlannedClasses !== undefined)
      updateData.totalPlannedClasses = payload.totalPlannedClasses;
    if (payload.maxSeats !== undefined) updateData.maxSeats = payload.maxSeats;
    if (payload.isFloated !== undefined) updateData.isFloated = payload.isFloated;
    await updateDoc(ref, updateData);
    return { message: 'Subject updated.' };
  },

  deleteSubject: async (code: string) => {
    const scode = code.toUpperCase();
    const batch = writeBatch(db);
    batch.delete(doc(db, 'subjects', scode));
    const [enrSnap, attSnap, odSnap] = await Promise.all([
      getDocs(query(collection(db, 'enrollments'), where('subjectCode', '==', scode))),
      getDocs(query(collection(db, 'attendance'), where('subjectCode', '==', scode))),
      getDocs(query(collection(db, 'odRequests'), where('subjectCode', '==', scode))),
    ]);
    enrSnap.forEach((d) => batch.delete(d.ref));
    attSnap.forEach((d) => batch.delete(d.ref));
    odSnap.forEach((d) => batch.delete(d.ref));
    await batch.commit();
    return { message: 'Subject and related records removed.' };
  },

  getSubjectEnrollments: async (code: string): Promise<EnrolledStudent[]> => {
    const scode = code.toUpperCase();
    const [enrSnap, stSnap] = await Promise.all([
      getDocs(query(collection(db, 'enrollments'), where('subjectCode', '==', scode))),
      getDocs(collection(db, 'students')),
    ]);
    const stMap = new Map(stSnap.docs.map((d) => [d.id, d.data() as RawStudent]));
    const list: EnrolledStudent[] = [];
    enrSnap.forEach((d) => {
      const e = d.data() as RawEnrollment;
      const st = stMap.get(e.studentId);
      if (st) {
        list.push({
          studentId: st.id,
          studentName: st.name,
          department: st.department,
          semester: st.semester,
          section: st.section,
        });
      }
    });
    return list;
  },

  assignEnrollment: async (payload: {
    mode: 'student' | 'group';
    subjectCode: string;
    studentId?: string;
    department?: string;
    section?: string;
  }) => {
    const scode = payload.subjectCode.trim().toUpperCase();
    const subSnap = await getDoc(doc(db, 'subjects', scode));
    if (!subSnap.exists()) throw new Error('Subject not found.');
    const sub = subSnap.data() as Subject;

    if (payload.mode === 'group') {
      const dept = (payload.department || 'ALL').trim().toUpperCase();
      const sec = (payload.section || '').trim().toUpperCase();
      const stSnap = await getDocs(collection(db, 'students'));
      let added = 0;
      let skipped = 0;
      const batch = writeBatch(db);
      for (const d of stSnap.docs) {
        const st = d.data() as RawStudent;
        if (st.semester !== sub.semester) continue;
        if (dept !== 'ALL' && st.department !== dept) continue;
        if (sec && st.section !== sec) continue;
        const enrId = `${st.id}_${scode}`;
        if ((await getDoc(doc(db, 'enrollments', enrId))).exists()) {
          skipped++;
        } else {
          batch.set(doc(db, 'enrollments', enrId), {
            studentId: st.id,
            subjectCode: scode,
          } satisfies RawEnrollment);
          added++;
        }
      }
      if (added > 0) await batch.commit();
      return { message: 'Group assignment completed.', added, skipped };
    }

    const sid = (payload.studentId || '').trim().toUpperCase();
    await runTransaction(db, async (tx) => {
      /* Canonical read order: student -> subject -> enrollment (deadlock-free) */
      const stRef = doc(db, 'students', sid);
      const subRef = doc(db, 'subjects', scode);
      const enrRef = doc(db, 'enrollments', `${sid}_${scode}`);

      const [stDoc, subDoc, enrDoc] = await Promise.all([
        tx.get(stRef),
        tx.get(subRef),
        tx.get(enrRef),
      ]);

      if (!stDoc.exists()) throw new Error('Student not found.');
      if (!subDoc.exists()) throw new Error('Subject not found.');
      const stData = stDoc.data() as RawStudent;
      const subData = subDoc.data() as Partial<Subject>;

      if (stData.semester !== subData.semester) {
        throw new Error(
          `Semester mismatch: Student ${stData.id} is in Sem ${stData.semester}, subject is Sem ${subData.semester}.`
        );
      }
      if (enrDoc.exists()) {
        throw new Error('Student is already enrolled in this subject.');
      }

      const maxSeats = subData.maxSeats ?? 60;
      const currentCount = subData.enrolledCount ?? 0;
      if (currentCount >= maxSeats) {
        throw new Error(`Course ${scode} is full (${currentCount}/${maxSeats} seats).`);
      }

      tx.set(enrRef, { studentId: sid, subjectCode: scode } satisfies RawEnrollment);
      tx.update(subRef, { enrolledCount: currentCount + 1 });
    });
    return { message: 'Student assigned to subject.' };
  },

  unassignEnrollment: async (studentId: string, subjectCode: string) => {
    const sid = studentId.toUpperCase();
    const scode = subjectCode.toUpperCase();

    await runTransaction(db, async (tx) => {
      const subRef = doc(db, 'subjects', scode);
      const enrRef = doc(db, 'enrollments', `${sid}_${scode}`);
      const [subDoc, enrDoc] = await Promise.all([tx.get(subRef), tx.get(enrRef)]);

      if (enrDoc.exists()) {
        tx.delete(enrRef);
        if (subDoc.exists()) {
          const currentCount = (subDoc.data() as Partial<Subject>).enrolledCount ?? 0;
          tx.update(subRef, { enrolledCount: Math.max(0, currentCount - 1) });
        }
      }
    });

    const attSnap = await getDocs(
      query(
        collection(db, 'attendance'),
        where('studentId', '==', sid),
        where('subjectCode', '==', scode)
      )
    );
    if (!attSnap.empty) {
      const batch = writeBatch(db);
      attSnap.forEach((d) => batch.delete(d.ref));
      await batch.commit();
    }
    return { message: 'Student unassigned from subject.' };
  },

  studentSelectCourse: async (studentId: string, subjectCode: string) => {
    const sid = studentId.trim().toUpperCase();
    const scode = subjectCode.trim().toUpperCase();

    await runTransaction(db, async (tx) => {
      /* Canonical read order: student -> subject -> enrollment (atomic & deadlock-free) */
      const stRef = doc(db, 'students', sid);
      const subRef = doc(db, 'subjects', scode);
      const enrRef = doc(db, 'enrollments', `${sid}_${scode}`);

      const [stDoc, subDoc, enrDoc] = await Promise.all([
        tx.get(stRef),
        tx.get(subRef),
        tx.get(enrRef),
      ]);

      if (!stDoc.exists()) throw new Error('Student profile not found.');
      if (!subDoc.exists()) throw new Error('Subject not found.');

      const stData = stDoc.data() as RawStudent;
      const subData = subDoc.data() as Partial<Subject>;

      if (!(subData.isFloated ?? true)) {
        throw new Error(`Course ${scode} is currently closed for registration.`);
      }
      if (stData.semester !== subData.semester) {
        throw new Error(
          `Semester mismatch: You are in Sem ${stData.semester}, but ${scode} is for Sem ${subData.semester}.`
        );
      }
      if (enrDoc.exists()) {
        throw new Error(`You are already enrolled in ${scode}.`);
      }

      const maxSeats = subData.maxSeats ?? 60;
      const currentCount = subData.enrolledCount ?? 0;
      if (currentCount >= maxSeats) {
        throw new Error(`Course ${scode} is full (${currentCount}/${maxSeats} seats taken).`);
      }

      tx.set(enrRef, { studentId: sid, subjectCode: scode } satisfies RawEnrollment);
      tx.update(subRef, { enrolledCount: currentCount + 1 });
    });

    return { message: `Successfully enrolled in ${scode}.` };
  },

  studentDropCourse: async (studentId: string, subjectCode: string) => {
    const sid = studentId.trim().toUpperCase();
    const scode = subjectCode.trim().toUpperCase();

    await runTransaction(db, async (tx) => {
      const subRef = doc(db, 'subjects', scode);
      const enrRef = doc(db, 'enrollments', `${sid}_${scode}`);
      const [subDoc, enrDoc] = await Promise.all([tx.get(subRef), tx.get(enrRef)]);

      if (!enrDoc.exists()) {
        throw new Error(`You are not enrolled in ${scode}.`);
      }
      tx.delete(enrRef);
      if (subDoc.exists()) {
        const currentCount = (subDoc.data() as Partial<Subject>).enrolledCount ?? 0;
        tx.update(subRef, { enrolledCount: Math.max(0, currentCount - 1) });
      }
    });

    return { message: `Dropped course ${scode}.` };
  },

  getAttendance: async (params?: { studentId?: string; subjectCode?: string; date?: string }) => {
    const user = getSessionUser();
    const { rawStudents, subjects, attendance } = await fetchCoreCollections();
    const stMap = new Map(rawStudents.map((s) => [s.id, s]));
    const subMap = new Map(subjects.map((s) => [s.code, s]));

    const sidFilter =
      user?.role === 'STUDENT' ? user.studentId : params?.studentId?.toUpperCase() || '';
    const codeFilter = params?.subjectCode?.toUpperCase() || '';
    const dateFilter = params?.date || '';
    const myFacultyCodes =
      user?.role === 'FACULTY'
        ? new Set(
            subjects
              .filter((sub) => isFacultyAssignedToSubject(user, sub.faculty))
              .map((sub) => sub.code)
          )
        : null;

    return attendance
      .filter((r) => {
        if (sidFilter && r.studentId !== sidFilter) return false;
        if (codeFilter && r.subjectCode !== codeFilter) return false;
        if (myFacultyCodes && !myFacultyCodes.has(r.subjectCode)) return false;
        if (dateFilter && r.date !== dateFilter) return false;
        return true;
      })
      .map((r) => ({
        ...r,
        studentName: stMap.get(r.studentId)?.name || 'Unknown',
        subjectName: subMap.get(r.subjectCode)?.name || 'Unknown',
        statusLabel: statusLabel(r.status),
      }));
  },

  markAttendanceBatch: async (payload: {
    subjectCode: string;
    date: string;
    sessionNo: number;
    records: Array<{ studentId: string; status: 0 | 1 | 2 }>;
  }) => {
    const scode = payload.subjectCode.trim().toUpperCase();
    let recorded = 0;
    let duplicates = 0;
    const batch = writeBatch(db);
    let baseId = Date.now();

    for (const rec of payload.records) {
      const sid = rec.studentId.trim().toUpperCase();
      const docId = `${sid}_${scode}_${payload.date}_${payload.sessionNo}`;
      const ref = doc(db, 'attendance', docId);
      if ((await getDoc(ref)).exists()) {
        duplicates++;
        continue;
      }
      batch.set(ref, {
        id: baseId++,
        studentId: sid,
        subjectCode: scode,
        date: payload.date,
        sessionNo: payload.sessionNo,
        status: rec.status,
      });
      recorded++;
    }
    if (recorded > 0) await batch.commit();
    return { recorded, duplicates, errors: 0 };
  },

  updateAttendance: async (id: number, status: 0 | 1 | 2) => {
    const snap = await getDocs(query(collection(db, 'attendance'), where('id', '==', id)));
    if (snap.empty) throw new Error('Attendance record not found.');
    await updateDoc(snap.docs[0].ref, { status, statusLabel: statusLabel(status) });
    return { message: 'Attendance record updated.' };
  },

  deleteAttendance: async (id: number) => {
    const snap = await getDocs(query(collection(db, 'attendance'), where('id', '==', id)));
    if (snap.empty) throw new Error('Attendance record not found.');
    await deleteDoc(snap.docs[0].ref);
    return { message: 'Attendance record deleted.' };
  },

  getEligibility: async (params?: { studentId?: string; subjectCode?: string; risk?: string }) => {
    const user = getSessionUser();
    const { rawStudents, subjects, enrollments, attendance, settings } =
      await fetchCoreCollections();
    const stMap = new Map(
      rawStudents.map((s) => [
        s.id,
        { ...s, attended: 0, conducted: 0, remaining: 0, overallPct: 0, hasData: false, riskLevel: 'SAFE' as RiskLevel },
      ])
    );
    const subMap = new Map(subjects.map((s) => [s.code, s]));

    const sidFilter =
      user?.role === 'STUDENT' ? user.studentId : params?.studentId?.toUpperCase() || '';
    const codeFilter = params?.subjectCode?.toUpperCase() || '';
    const riskFilter = params?.risk?.toUpperCase() || '';
    const myFacultyCodes =
      user?.role === 'FACULTY'
        ? new Set(
            subjects
              .filter((sub) => isFacultyAssignedToSubject(user, sub.faculty))
              .map((sub) => sub.code)
          )
        : null;

    const results: EligibilityRecord[] = [];
    for (const e of enrollments) {
      if (sidFilter && e.studentId !== sidFilter) continue;
      if (codeFilter && e.subjectCode !== codeFilter) continue;
      if (myFacultyCodes && !myFacultyCodes.has(e.subjectCode)) continue;
      const st = stMap.get(e.studentId);
      const sub = subMap.get(e.subjectCode);
      if (!st || !sub) continue;
      const se = computeSubjectEligibility(st, sub, attendance, settings);
      if (riskFilter && se.riskLevel !== riskFilter) continue;
      results.push(se);
    }
    return results;
  },

  simulateRecovery: async (payload: {
    studentId: string;
    subjectCode: string;
    futureAttend: number;
    futureMiss: number;
  }): Promise<RecoverySimulationResponse> => {
    const sid = payload.studentId.trim().toUpperCase();
    const scode = payload.subjectCode.trim().toUpperCase();
    const { rawStudents, subjects, enrollments, attendance, settings } =
      await fetchCoreCollections();
    const st = rawStudents.find((s) => s.id === sid);
    const sub = subjects.find((s) => s.code === scode);
    const enrolled = enrollments.some((e) => e.studentId === sid && e.subjectCode === scode);
    if (!st || !sub || !enrolled) {
      throw new Error('Student is not enrolled in this subject.');
    }

    const current = computeSubjectEligibility(
      { ...st, attended: 0, conducted: 0, remaining: 0, overallPct: 0, hasData: false, riskLevel: 'SAFE' },
      sub,
      attendance,
      settings
    );

    const futAtt = Math.max(0, payload.futureAttend);
    const futMiss = Math.max(0, payload.futureMiss);
    const newAtt = current.attended + futAtt;
    const newCond = current.conducted + futAtt + futMiss;
    const simPct = newCond > 0 ? Number(((100 * newAtt) / newCond).toFixed(2)) : 0;
    const thr = settings.minAttendancePct;

    const rem = current.remaining;
    const scenAtt = [rem, Math.floor((rem * 3) / 4), Math.floor(rem / 2)];
    const scenLabels = [
      'Best Case (Attend 100% remaining)',
      'Moderate (Attend 75% remaining)',
      'Half (Attend 50% remaining)',
    ];

    return {
      current,
      simulation: {
        futureAttend: futAtt,
        futureMiss: futMiss,
        projectedAttended: newAtt,
        projectedConducted: newCond,
        projectedPct: simPct,
        isEligible: newCond > 0 && simPct + 1e-9 >= thr,
      },
      scenarios: scenLabels.map((label, i) => {
        const pAtt = current.attended + scenAtt[i];
        const pCond = current.conducted + rem;
        const pPct = pCond > 0 ? Number(((100 * pAtt) / pCond).toFixed(2)) : 0;
        return {
          label,
          attended: pAtt,
          conducted: pCond,
          pct: pPct,
          eligible: pCond > 0 && pPct + 1e-9 >= thr,
        };
      }),
    };
  },

  getSettings: async (): Promise<SystemSettings> => {
    const snap = await getDoc(doc(db, 'settings', 'institutional'));
    const s = snap.exists()
      ? { ...DEFAULT_SETTINGS, ...(snap.data() as Partial<SystemSettings>) }
      : DEFAULT_SETTINGS;
    s.odPolicyLabel = odPolicyLabel(s.odPolicy);
    return s;
  },

  updateSettings: async (payload: Partial<SystemSettings>): Promise<SystemSettings> => {
    const current = await api.getSettings();
    const updated: SystemSettings = { ...current, ...payload };
    updated.odPolicyLabel = odPolicyLabel(updated.odPolicy);
    await setDoc(doc(db, 'settings', 'institutional'), updated);
    return updated;
  },

  createBackup: async () => ({
    message: 'Cloud Firestore automatically persists and replicates all records in real time.',
  }),

  restoreBackup: async () => ({
    message: 'Data is synced directly from Cloud Firestore.',
  }),

  getOdRequests: async (params?: { status?: ODRequestStatus; studentId?: string }) => {
    const user = getSessionUser();
    const [odSnap, stSnap, subSnap] = await Promise.all([
      safeGetDocs(collection(db, 'odRequests')),
      safeGetDocs(collection(db, 'students')),
      safeGetDocs(collection(db, 'subjects')),
    ]);
    const stMap = new Map(stSnap.docs.map((d) => [d.id, d.data() as RawStudent]));
    const subMap = new Map(subSnap.docs.map((d) => [d.id, d.data() as Subject]));

    const sidFilter =
      user?.role === 'STUDENT' ? user.studentId : params?.studentId?.toUpperCase() || '';
    const statusFilter = params?.status || '';
    const myFacultyCodes =
      user?.role === 'FACULTY'
        ? new Set(
            Array.from(subMap.values())
              .filter((sub) => isFacultyAssignedToSubject(user, sub.faculty))
              .map((sub) => sub.code)
          )
        : null;

    return odSnap.docs
      .map((d) => d.data() as ODRequest)
      .filter((r) => {
        if (sidFilter && r.studentId !== sidFilter) return false;
        if (myFacultyCodes && !myFacultyCodes.has(r.subjectCode)) return false;
        if (statusFilter && r.status !== statusFilter) return false;
        return true;
      })
      .sort((a, b) => b.id - a.id)
      .map((r) => ({
        ...r,
        studentName: stMap.get(r.studentId)?.name || r.studentName || 'Unknown',
        department: stMap.get(r.studentId)?.department || r.department || '',
        subjectName: subMap.get(r.subjectCode)?.name || r.subjectName || '',
      }));
  },

  submitOdRequest: async (payload: {
    studentId?: string;
    subjectCode: string;
    date: string;
    sessionNo: number;
    reason: string;
  }) => {
    const user = getSessionUser();
    const sid = (
      user?.role === 'STUDENT' ? user.studentId : payload.studentId || ''
    )
      .trim()
      .toUpperCase();
    const scode = payload.subjectCode.trim().toUpperCase();
    const reason = payload.reason.trim();

    if (!sid || !scode || !payload.date || !reason) {
      throw new Error('Subject, date, session, and reason are required.');
    }

    const enrSnap = await getDoc(doc(db, 'enrollments', `${sid}_${scode}`));
    if (!enrSnap.exists()) {
      throw new Error('Student is not enrolled in this subject.');
    }

    const attId = `${sid}_${scode}_${payload.date}_${payload.sessionNo}`;
    const attSnap = await getDoc(doc(db, 'attendance', attId));
    if (attSnap.exists() && (attSnap.data() as AttendanceRecord).status === 2) {
      throw new Error('Attendance is already marked On-Duty for this session.');
    }

    const existingOd = await getDocs(
      query(
        collection(db, 'odRequests'),
        where('studentId', '==', sid),
        where('subjectCode', '==', scode),
        where('date', '==', payload.date),
        where('sessionNo', '==', payload.sessionNo)
      )
    );
    const hasActive = existingOd.docs.some((d) => {
      const st = (d.data() as ODRequest).status;
      return st === 'PENDING' || st === 'APPROVED';
    });
    if (hasActive) {
      throw new Error('An active or approved OD request already exists for this session.');
    }

    const id = Date.now();
    const req: ODRequest = {
      id,
      studentId: sid,
      studentName: user?.fullName || '',
      department: '',
      subjectCode: scode,
      subjectName: '',
      date: payload.date,
      sessionNo: payload.sessionNo,
      reason,
      status: 'PENDING',
      reviewedBy: '',
      reviewNote: '',
      createdAt: new Date().toISOString().slice(0, 19).replace('T', ' '),
    };
    await setDoc(doc(db, 'odRequests', String(id)), req);
    return { id, message: 'On-Duty request submitted for faculty/admin approval.' };
  },

  reviewOdRequest: async (id: number, action: 'APPROVE' | 'REJECT', reviewNote?: string) => {
    const user = getSessionUser();
    const ref = doc(db, 'odRequests', String(id));
    const snap = await getDoc(ref);
    if (!snap.exists()) throw new Error('OD request not found.');
    const req = snap.data() as ODRequest;
    if (req.status !== 'PENDING') {
      throw new Error('Only PENDING OD requests can be reviewed.');
    }

    const decision: ODRequestStatus = action === 'APPROVE' ? 'APPROVED' : 'REJECTED';
    await updateDoc(ref, {
      status: decision,
      reviewedBy: user?.fullName || 'Administrator',
      reviewNote: (reviewNote || '').trim(),
    });

    if (decision === 'APPROVED') {
      const attId = `${req.studentId}_${req.subjectCode}_${req.date}_${req.sessionNo}`;
      const attRef = doc(db, 'attendance', attId);
      const attSnap = await getDoc(attRef);
      if (attSnap.exists()) {
        await updateDoc(attRef, { status: 2, statusLabel: 'On-Duty' });
      } else {
        await setDoc(attRef, {
          id: Date.now(),
          studentId: req.studentId,
          subjectCode: req.subjectCode,
          date: req.date,
          sessionNo: req.sessionNo,
          status: 2,
        });
      }
      return { message: 'OD request approved and attendance updated to On-Duty.' };
    }

    return { message: 'OD request rejected.' };
  },

  cancelOdRequest: async (id: number) => {
    const ref = doc(db, 'odRequests', String(id));
    const snap = await getDoc(ref);
    if (!snap.exists()) throw new Error('OD request not found.');
    if ((snap.data() as ODRequest).status !== 'PENDING') {
      throw new Error('Only PENDING OD requests can be cancelled.');
    }
    await deleteDoc(ref);
    return { message: 'OD request cancelled.' };
  },

  downloadCsvReport: async (
    type: 'eligibility' | 'risk' | 'recovery' | 'class_summary',
    studentId?: string
  ) => {
    const today = new Date().toISOString().slice(0, 10);
    let csv = '';

    if (type === 'class_summary') {
      const students = await api.getStudents();
      csv =
        'ReportDate,StudentID,StudentName,Department,Year,Semester,Section,OverallAttended,OverallConducted,OverallPct,OverallRisk\n';
      for (const s of students) {
        csv += `${today},"${s.id}","${s.name}","${s.department}",${s.year},${s.semester},"${s.section}",${s.attended},${s.conducted},${s.overallPct.toFixed(2)},${s.riskLevel}\n`;
      }
    } else {
      const elig = await api.getEligibility({ studentId });
      if (type === 'risk') {
        csv =
          'ReportDate,StudentID,StudentName,Department,SubjectCode,CurrentPct,MaxPossiblePct,RiskLevel,Explanation\n';
        for (const r of elig.filter((x) => x.riskLevel !== 'SAFE')) {
          csv += `${today},"${r.studentId}","${r.studentName}","${r.department}","${r.subjectCode}",${r.currentPct.toFixed(2)},${r.maxPossiblePct.toFixed(2)},${r.riskLevel},"${r.explanation}"\n`;
        }
      } else if (type === 'recovery') {
        csv =
          'ReportDate,StudentID,StudentName,SubjectCode,Attended,Conducted,Remaining,CurrentPct,MaxPossiblePct,ClassesNeeded,SafeSkipsLeft,Recoverable\n';
        for (const r of elig) {
          csv += `${today},"${r.studentId}","${r.studentName}","${r.subjectCode}",${r.attended},${r.conducted},${r.remaining},${r.currentPct.toFixed(2)},${r.maxPossiblePct.toFixed(2)},${r.isRecoverable ? r.classesNeeded : -1},${r.safeSkipsLeft},${r.isRecoverable ? 'YES' : 'NO'}\n`;
        }
      } else {
        csv =
          'ReportDate,StudentID,StudentName,Department,SubjectCode,Attended,Conducted,Percentage,Eligible,RiskLevel,Explanation\n';
        for (const r of elig) {
          csv += `${today},"${r.studentId}","${r.studentName}","${r.department}","${r.subjectCode}",${r.attended},${r.conducted},${r.currentPct.toFixed(2)},${r.isEligible ? 'YES' : 'NO'},${r.riskLevel},"${r.explanation}"\n`;
        }
      }
    }

    const blob = new Blob([csv], { type: 'text/csv;charset=utf-8;' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `${type}_report_${today}.csv`;
    document.body.appendChild(a);
    a.click();
    a.remove();
    URL.revokeObjectURL(url);
  },

  getCsvUrl: (type: 'eligibility' | 'risk' | 'recovery' | 'class_summary', studentId?: string) => {
    const q = new URLSearchParams({ type });
    if (studentId) q.set('studentId', studentId);
    return `/api/reports/csv?${q.toString()}`;
  },
};

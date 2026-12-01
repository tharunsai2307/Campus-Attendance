export type RiskLevel = 'SAFE' | 'WARNING' | 'CRITICAL' | 'INELIGIBLE';
export type UserRole = 'ADMIN' | 'FACULTY' | 'STUDENT';
export type ODRequestStatus = 'PENDING' | 'APPROVED' | 'REJECTED';

export interface ODRequest {
  id: number;
  studentId: string;
  studentName: string;
  department: string;
  subjectCode: string;
  subjectName: string;
  date: string;
  sessionNo: number;
  reason: string;
  status: ODRequestStatus;
  reviewedBy: string;
  reviewNote: string;
  createdAt: string;
}

export interface AuthUser {
  token: string;
  username: string;
  fullName: string;
  role: UserRole;
  studentId: string;
}

export interface Student {
  id: string;
  name: string;
  department: string;
  year: number;
  semester: number;
  section: string;
  email: string;
  attended: number;
  conducted: number;
  remaining: number;
  overallPct: number;
  hasData: boolean;
  riskLevel: RiskLevel;
}

export interface Subject {
  code: string;
  name: string;
  faculty: string;
  semester: number;
  totalPlannedClasses: number;
  enrolledCount: number;
  maxSeats: number;
  isFloated: boolean;
}

export interface EnrolledStudent {
  studentId: string;
  studentName: string;
  department: string;
  semester: number;
  section: string;
}

export interface AttendanceRecord {
  id: number;
  studentId: string;
  studentName: string;
  subjectCode: string;
  subjectName: string;
  date: string;
  sessionNo: number;
  status: 0 | 1 | 2;
  statusLabel: 'Present' | 'Absent' | 'On-Duty';
}

export interface EligibilityRecord {
  studentId: string;
  studentName: string;
  department: string;
  semester: number;
  section: string;
  subjectCode: string;
  subjectName: string;
  present: number;
  absent: number;
  onDuty: number;
  attended: number;
  conducted: number;
  planned: number;
  remaining: number;
  currentPct: number;
  maxPossiblePct: number;
  classesNeeded: number;
  safeSkipsLeft: number;
  hasData: boolean;
  isEligible: boolean;
  isRecoverable: boolean;
  riskLevel: RiskLevel;
  explanation: string;
}

export interface SystemSettings {
  minAttendancePct: number;
  safeMarginPct: number;
  warningBelowMarginPct: number;
  odPolicy: 0 | 1 | 2;
  odPolicyLabel: string;
  defaultPlannedClasses: number;
  useColors: boolean;
}

export interface AnalyticsPayload {
  overview: {
    totalStudents: number;
    totalSubjects: number;
    totalEnrollments: number;
    totalAttendanceRecords: number;
    studentsWithData: number;
    eligibleStudents: number;
    campusAveragePct: number;
    overallRisk: { safe: number; warning: number; critical: number; ineligible: number };
    enrollmentRisk: { safe: number; warning: number; critical: number; ineligible: number };
    highestStudent: { id: string; name: string; pct: number } | null;
    lowestStudent: { id: string; name: string; pct: number } | null;
  };
  subjectComparison: Array<{
    code: string;
    name: string;
    faculty: string;
    semester: number;
    enrolled: number;
    avgPct: number;
    eligible: number;
    atRisk: number;
  }>;
  departmentStats: Array<{
    department: string;
    students: number;
    avgPct: number;
    eligible: number;
  }>;
  distribution: Array<{
    range: string;
    count: number;
  }>;
  settings: SystemSettings;
}

export interface RecoverySimulationResponse {
  current: EligibilityRecord;
  simulation: {
    futureAttend: number;
    futureMiss: number;
    projectedAttended: number;
    projectedConducted: number;
    projectedPct: number;
    isEligible: boolean;
  };
  scenarios: Array<{
    label: string;
    attended: number;
    conducted: number;
    pct: number;
    eligible: boolean;
  }>;
}

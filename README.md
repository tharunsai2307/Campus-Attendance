# Campus Attendance and Eligibility Analyzer

A full-stack academic attendance management, eligibility analysis, and risk analytics platform powered by a **C11 core & REST API server** and a **React + TypeScript + Vite + Tailwind CSS** web dashboard (while preserving the original C11 CLI application).

## Architecture

- **C11 Core Engine (`src/` & `include/`)**:
  - `student.c`, `subject.c`, `attendance.c`, `eligibility.c`, `analytics.c`, `reports.c`, `storage.c`, `utils.c`
  - Persistent binary `.dat` storage (`data/students.dat`, `subjects.dat`, `enrollments.dat`, `attendance.dat`, `settings.dat`) with magic-header validation and backups in `data/backups/`.
- **C11 REST API Server (`src/server.c`, `src/json_util.c`)**:
  - Lightweight WinSock2/POSIX HTTP/1.1 REST API server (`CampusAttendanceServer.exe`) listening on port `8080`.
  - Exposes `/api/dashboard`, `/api/students`, `/api/subjects`, `/api/enrollments`, `/api/attendance`, `/api/eligibility`, `/api/recovery/simulate`, `/api/risk`, `/api/reports/csv`, `/api/settings`, `/api/backup`, `/api/restore`, and `/api/sample-data`.
  - Also serves the production frontend build (`web/dist/`) when built.
- **Web Frontend (`web/`)**:
  - React 18, TypeScript, Vite, Tailwind CSS, Recharts, Lucide icons, and Firebase Analytics (`web/src/lib/firebase.ts`).
  - Navigation: Dashboard, Students, Subjects, Attendance, Eligibility (with Recovery Simulator), Risk Analysis, and Analytics (with CSV Reports & Institutional Settings).

## Building & Running

### 1. Build the C Backend & CLI (Windows MinGW-w64)
```powershell
cd CampusAttendanceAnalyzer
mingw32-make
```
This builds:
- `CampusAttendanceServer.exe` (REST API server on `http://localhost:8080`)
- `CampusAttendanceAnalyzer.exe` (original interactive CLI)

### 2. Run the Web Application

**Option A: Development Mode (C Backend + Vite Dev Server)**
Terminal 1:
```powershell
cd CampusAttendanceAnalyzer
.\CampusAttendanceServer.exe
```
Terminal 2:
```powershell
cd CampusAttendanceAnalyzer\web
npm install
npm run dev
```
Open `http://localhost:5173`.

**Option B: Single-Server Production Mode**
```powershell
cd CampusAttendanceAnalyzer\web
npm run build
cd ..
.\CampusAttendanceServer.exe
```
Open `http://localhost:8080`.

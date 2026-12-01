CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2 -Iinclude
LDFLAGS = -lm
SERVER_LDFLAGS = -lm -lws2_32

CORE_SRCS = src/student.c \
            src/subject.c \
            src/attendance.c \
            src/eligibility.c \
            src/analytics.c \
            src/reports.c \
            src/od_request.c \
            src/storage.c \
            src/utils.c

CLI_SRCS = src/main.c $(CORE_SRCS)
SERVER_SRCS = src/server.c src/json_util.c $(CORE_SRCS)

CLI_OBJS = $(CLI_SRCS:.c=.o)
SERVER_OBJS = $(SERVER_SRCS:.c=.o)

CLI_TARGET = CampusAttendanceAnalyzer.exe
SERVER_TARGET = CampusAttendanceServer.exe

.PHONY: all cli server clean

all: $(CLI_TARGET) $(SERVER_TARGET)

cli: $(CLI_TARGET)

server: $(SERVER_TARGET)

$(CLI_TARGET): $(CLI_OBJS)
	$(CC) $(CFLAGS) $(CLI_OBJS) -o $(CLI_TARGET) $(LDFLAGS)

$(SERVER_TARGET): $(SERVER_OBJS)
	$(CC) $(CFLAGS) $(SERVER_OBJS) -o $(SERVER_TARGET) $(SERVER_LDFLAGS)

src/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	cmd /c "del /Q src\*.o $(CLI_TARGET) $(SERVER_TARGET) 2>nul" || rm -f src/*.o $(CLI_TARGET) $(SERVER_TARGET)

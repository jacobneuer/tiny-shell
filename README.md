# Tiny Shell

A Unix-like shell implemented in C with foreground and background job control, built-in job management commands, and signal-aware process handling.

This project was originally developed as an operating systems assignment and then cleaned up into a standalone repository presentation. The core focus is implementing a minimal interactive shell that can launch programs, track running jobs, and respond correctly to terminal signals.

## Overview

The shell reads commands from standard input, parses them into arguments, recognizes built-in commands, and otherwise launches external programs with `fork` and `exec`. It keeps a table of active jobs and coordinates shell state with child process state using signal handlers.

The implementation supports the core mechanics of job control without trying to be a full POSIX shell.

## Features

- Execute external programs entered at the prompt
- Run jobs in the foreground or background using `&`
- Track active jobs in an internal job table
- Support built-in job management commands
- Handle `Ctrl-C` and `Ctrl-Z` using signal handlers
- Reap terminated and stopped children via `SIGCHLD`
- Resume stopped jobs in the foreground or background

## Systems Concepts Demonstrated

- `fork`, `exec`, and `wait` process lifecycle management
- Unix process groups for proper shell job control
- Signal handling with `SIGINT`, `SIGTSTP`, and `SIGCHLD`
- Coordinating synchronous shell logic with asynchronous child state changes
- Building a small command interpreter in C

## Project Structure

```text
tiny-shell/
├── .gitignore
├── Makefile
├── README.md
└── tsh.c
```

## Build

Compile the shell with:

```bash
make
```

This produces:

```bash
./tsh
```

## Run

Start the shell:

```bash
./tsh
```

Example commands:

```bash
/bin/ls
/bin/sleep 30 &
jobs
fg %1
```

Foreground jobs block the prompt until completion. Background jobs return control to the shell immediately and remain visible in the job list.

## Implementation Details

The shell maintains a fixed-size job table containing:

- process ID
- job ID
- job state
- original command line

When a non-built-in command is entered, the shell:

1. Parses the input into argument vectors
2. Checks whether the command is built in
3. Forks a child process
4. Places the child in its own process group
5. Executes the requested program
6. Records the process in the shell’s job table
7. Waits only when the job is running in the foreground

Signal handlers are responsible for keeping the job table synchronized with actual child state changes. That includes terminated children, interrupted foreground jobs, and stopped jobs that can later be resumed.

## Limitations

This is intentionally a compact teaching shell. It does not aim to support:

- pipes
- redirection
- shell scripting
- advanced quoting and expansion behavior
- the broader feature set of production Unix shells

## Author

Jacob Neuer

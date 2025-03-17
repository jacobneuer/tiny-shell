/*
 * tsh - Make your own shell
 *
 * Jacob Neuer
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>

/* Misc manifest constants */
#define MAXLINE    1024   /* max line size */
#define MAXARGS     128   /* max args on a command line */
#define MAXJOBS      16   /* max jobs at any point in time */
#define MAXJID    1<<16   /* max job ID */

/* Job states */
#define UNDEF 0 /* undefined */
#define FG 1    /* running in foreground */
#define BG 2    /* running in background */
#define ST 3    /* stopped */

/*
 * Jobs states: FG (foreground), BG (background), ST (stopped)
 * Job state transitions and enabling actions:
 *     FG -> ST  : ctrl-z
 *     ST -> FG  : fg command
 *     ST -> BG  : bg command
 *     BG -> FG  : fg command
 * At most 1 job can be in the FG state.
 */

/* Global variables */
extern char **environ;      /* defined in libc */
char prompt[] = "tsh> ";    /* command line prompt (DO NOT CHANGE) */
int verbose = 0;            /* if true, print additional output */
int nextjid = 1;            /* next job ID to allocate */
char sbuf[MAXLINE];         /* for composing sprintf messages */

struct job_t {              /* The job struct */
    pid_t pid;              /* job PID */
    int jid;                /* job ID [1, 2, ...] */
    int state;              /* UNDEF, BG, FG, or ST */
    char cmdline[MAXLINE];  /* command line */
};
struct job_t jobs[MAXJOBS]; /* The job list */
/* End global variables */


/* Function prototypes */

/* Here are the functions that you will implement */
void eval(char *cmdline);
int builtin_cmd(char **argv);
void do_bgfg(char **argv);
void waitfg(pid_t pid);

void sigchld_handler(int sig);
void sigtstp_handler(int sig);
void sigint_handler(int sig);

/* Here are helper routines that we've provided for you */
int parseline(const char *cmdline, char **argv);
void sigquit_handler(int sig);

void clearjob(struct job_t *job);
void initjobs(struct job_t *jobs);
int maxjid(struct job_t *jobs);
int addjob(struct job_t *jobs, pid_t pid, int state, char *cmdline);
int deletejob(struct job_t *jobs, pid_t pid);
pid_t fgpid(struct job_t *jobs);
struct job_t *getjobpid(struct job_t *jobs, pid_t pid);
struct job_t *getjobjid(struct job_t *jobs, int jid);
int pid2jid(pid_t pid);
void listjobs(struct job_t *jobs);

void usage(void);
void unix_error(char *msg);
void app_error(char *msg);
typedef void handler_t(int);
handler_t *Signal(int signum, handler_t *handler);

/*
 * main - The shell's main routine
 */
int main(int argc, char **argv)
{
    char c;
    char cmdline[MAXLINE];
    int emit_prompt = 1; /* emit prompt (default) */

    /* Redirect stderr to stdout (so that driver will get all output
     * on the pipe connected to stdout) */
    dup2(1, 2);

    /* Parse the command line */
    while ((c = getopt(argc, argv, "hvp")) != EOF) {
        switch (c) {
        case 'h':             /* print help message */
            usage();
	    break;
        case 'v':             /* emit additional diagnostic info */
            verbose = 1;
	    break;
        case 'p':             /* don't print a prompt */
            emit_prompt = 0;  /* handy for automatic testing */
	    break;
	default:
            usage();
	}
    }

    /* Install the signal handlers */

    /* These are the ones you will need to implement */
    Signal(SIGINT,  sigint_handler);   /* ctrl-c */
    Signal(SIGTSTP, sigtstp_handler);  /* ctrl-z */
    Signal(SIGCHLD, sigchld_handler);  /* Terminated or stopped child */

    /* This one provides a clean way to kill the shell */
    Signal(SIGQUIT, sigquit_handler);

    /* Initialize the job list */
    initjobs(jobs);

    /* Execute the shell's read/eval loop */
    while (1) {

	/* Read command line */
	if (emit_prompt) {
	    printf("%s", prompt);
	    fflush(stdout);
	}
	if ((fgets(cmdline, MAXLINE, stdin) == NULL) && ferror(stdin))
	    app_error("fgets error");
	if (feof(stdin)) { /* End of file (ctrl-d) */
	    fflush(stdout);
	    exit(0);
	}

	/* Evaluate the command line */
	eval(cmdline);
	fflush(stdout);
	fflush(stdout);
    }

    exit(0); /* control never reaches here */
}

/*
 * eval - Evaluate the command line that the user has just typed in
 *
 * If the user has requested a built-in command (quit, jobs, bg or fg)
 * then execute it immediately. Otherwise, fork a child process and
 * run the job in the context of the child. If the job is running in
 * the foreground, wait for it to terminate and then return.  Note:
 * each child process must have a unique process group ID so that our
 * background children don't receive SIGINT (SIGTSTP) from the kernel
 * when we type ctrl-c (ctrl-z) at the keyboard.
*/
void eval(char *cmdline)
{
    //The first thing we want to do is create a new array of strings to hold the arguments
    char *argv[MAXARGS];
    //Then we'll create an int to hold the return value of the parseline function
    int background = parseline(cmdline, argv);
	//We then want to invoke the builtin_cmd function to check if the command is a built in command
    int buildInCommand = builtin_cmd(argv);
    //If the command is not a built in command, we want to fork a child process
    if (!buildInCommand) {
      //We'll create a new pid_t variable to hold the return value of the fork function
      int pid = fork();
      //If the pid is 0, we know that we are in the child process
      if (pid == 0) {
      	 //Ensure that the child process is in a new process group
      	 setpgid(0, 0);
         //Invoke the execution vector function to execute the command
         int exec = execv(argv[0], argv);
         //If the execve function returns -1, we know that the command was not executed
         if (exec < 0) {
			//Print an error message and exit the program
			printf("%s: Command not found\n", argv[0]);
         	exit(1);
		 }
	  }
	  //If the pid is greater than 0, we know that we are in the parent process
		addjob(jobs, pid, background ? BG : FG, cmdline);
		//If the background variable is 0, we know that the command is running in the foreground
		if (!background) {
	  		//Wait for the foreground job to finish
	  		waitfg(pid);
		}
		//If the background variable is 1, we know that the command is running in the background
		else {
	  		//Print the job id and the process id of the background job
			int jid = pid2jid(pid);
	  		printf("[%d] (%d) %s", jid, pid, cmdline);
		}
    }
}

/*
 * parseline - Parse the command line and build the argv array.
 *
 * Characters enclosed in single quotes are treated as a single
 * argument.  Return true if the user has requested a BG job, false if
 * the user has requested a FG job.
 */
int parseline(const char *cmdline, char **argv)
{
    static char array[MAXLINE]; /* holds local copy of command line */
    char *buf = array;          /* ptr that traverses command line */
    char *delim;                /* points to first space delimiter */
    int argc;                   /* number of args */
    int bg;                     /* background job? */

    strcpy(buf, cmdline);
    buf[strlen(buf)-1] = ' ';  /* replace trailing '\n' with space */
    while (*buf && (*buf == ' ')) /* ignore leading spaces */
	buf++;

    /* Build the argv list */
    argc = 0;
    if (*buf == '\'') {
	buf++;
	delim = strchr(buf, '\'');
    }
    else {
	delim = strchr(buf, ' ');
    }

    while (delim) {
	argv[argc++] = buf;
	*delim = '\0';
	buf = delim + 1;
	while (*buf && (*buf == ' ')) /* ignore spaces */
	       buf++;

	if (*buf == '\'') {
	    buf++;
	    delim = strchr(buf, '\'');
	}
	else {
	    delim = strchr(buf, ' ');
	}
    }
    argv[argc] = NULL;

    if (argc == 0)  /* ignore blank line */
	return 1;

    /* should the job run in the background? */
    if ((bg = (*argv[argc-1] == '&')) != 0) {
	argv[--argc] = NULL;
    }
    return bg;
}

/*
 * builtin_cmd - If the user has typed a built-in command then execute
 *    it immediately.
 */
int builtin_cmd(char **argv)
{
    //Save the first argument in the command line to a string
    char *command = argv[0];
    //If the command is quit, we want to exit the shell
    if(strcmp(command, "quit") == 0){
		exit(0);
	}
	//If the command is jobs, we want to list the jobs
	if(strcmp(command, "jobs") == 0) {
		listjobs(jobs);
		return 1;
	}
	//If the command is fg or bg, we want to execute the do_bgfg function
	if(strcmp(command, "fg") == 0 || strcmp(command, "bg") == 0) {
		do_bgfg(argv);
		return 1;
	}
    return 0;     /* not a builtin command */
}

/*
 * do_bgfg - Execute the builtin bg and fg commands
 */
void do_bgfg(char **argv)
{
    struct job_t *j;
	char *command = argv[0];
	char *argument = argv[1];

	//If the argument is null, we know that the user did not provide an argument
	if (argument == NULL) {
		printf("%s command requires PID or %%jobid argument\n", command);
		return;
	}

	//If the argument is not a number, we know that the argument is invalid
	if (!isdigit(argument[0]) && argument[0] != '%') {
		printf("%s: argument must be a PID or %%jobid\n", command);
		return;
	}

	if (argument[0] == '%') {
		//Get the job ID from the next index in the array
		int jid = atoi(argument + 1);
		//Get the job from the job ID
		j = getjobjid(jobs, jid);
		//If the job is 0, we know that the job does not exist
		if (j == NULL) {
			printf("%%%d: No such job\n", jid);
			return;
		}
	}
	//If the argument is not a job ID, we know that it is a process ID
	else {
		//Get the process ID from the argument
		pid_t pid = atoi(argument);
		//Get the job from the process ID
		j = getjobpid(jobs, pid);
		//If the job is 0, we know that the job does not exist
		if (j == NULL) {
			printf("(%d): No such process\n", pid);
			return;
		}
	}

	//Background logic
	if (strcmp(command, "bg") == 0) {
		//Set the state of the job to background
		j->state = BG;
		//Send a SIGCONT signal to the job
		kill(-(j->pid), SIGCONT);
		//Print a message
		printf("[%d] (%d) %s", j->jid, j->pid, j->cmdline);
	}
	//Foreground logic
	else if (strcmp(command, "fg") == 0) {
		//Set the state of the job to foreground
		j->state = FG;
		//Send a SIGCONT signal to the job
		kill(-(j->pid), SIGCONT);
		//Wait for the foreground job to finish
		waitfg(j->pid);
	}
}

/*
 * waitfg - Block until process pid is no longer the foreground process
 */
void waitfg(pid_t pid)
{
	//Get the job ID from the process ID
	struct job_t *j = getjobpid(jobs, pid);

	//If the job is 0, we know that the job does not exist
	if (j == 0) {
		return;
	}

	//If the job is in the foreground, we want to wait for the job to finish
	while (j->pid == pid && j->state == FG) {
		sleep(1);
	}
}

/*****************
 * Signal handlers
 *****************/

/*
 * sigchld_handler - The kernel sends a SIGCHLD to the shell whenever
 *     a child job terminates (becomes a zombie), or stops because it
 *     received a SIGSTOP or SIGTSTP signal. The handler reaps all
 *     available zombie children, but doesn't wait for any other
 *     currently running children to terminate.
 */
void sigchld_handler(int sig)
{
	pid_t pid;
	int status;
	int moreChidlren = 1;
	//While there are more children to reap
	while (moreChidlren) {
		pid = waitpid(-1, &status, WUNTRACED | WNOHANG);
		//If the pid is less than 0, we know that there are no more children to reap
		if (pid <= 0) {
			moreChidlren = 0;
		}
		//Check if the child process was terminated normally
		if (WIFEXITED(status)) {
			//Delete the job from the job list
			deletejob(jobs, pid);
		}
		//Check if the child process was terminated by a signal
		else if (WIFSIGNALED(status)) {
			//Try to delete the job from the job list
			int childJid = pid2jid(pid);
			int deleted = deletejob(jobs, pid);
			if (deleted) {
				//Print a message if the job was successfully deleted
				printf("Job [%d] (%d) terminated by signal %d\n", childJid, pid, WTERMSIG(status));
			}
		}
		else if (WIFSTOPPED(status)) {
			//Get the job ID from the process ID
			struct job_t *j = getjobpid(jobs, pid);
			//If the job is 0, we know that the job does not exist
			if (!j) {
				return;
			}
			//Set the state of the job to stopped
			j->state = ST;
			//Print a message
			printf("Job [%d] (%d) stopped by signal %d\n", j->jid, j->pid, WSTOPSIG(status));
		}
	}
}

/*
 * sigint_handler - The kernel sends a SIGINT to the shell whenver the
 *    user types ctrl-c at the keyboard.  Catch it and send it along
 *    to the foreground job.
 */
void sigint_handler(int sig)
{
	//Get the process ID of the foreground job
	pid_t pid = fgpid(jobs);
	//If the process ID is greater than 0, we know that the foreground job exists
	if (pid > 0) {
		//Kill the foreground job and print a message
		kill(-pid, SIGINT);
	}
}

/*
 * sigtstp_handler - The kernel sends a SIGTSTP to the shell whenever
 *     the user types ctrl-z at the keyboard. Catch it and suspend the
 *     foreground job by sending it a SIGTSTP.
 */
void sigtstp_handler(int sig)
{
	//Get the process ID of the foreground job
	pid_t pid = fgpid(jobs);
	//If the process ID is greater than 0, we know that the foreground job exists
	if (pid > 0) {
		//Kill the foreground job and print a message
		kill(-pid, SIGTSTP);
	}
}

/*********************
 * End signal handlers
 *********************/

/*****************
 * Helper routines that manipulate the job list
 ****************/

/* clearjob - Clear the entries in a job struct */
void clearjob(struct job_t *job) {
    job->pid = 0;
    job->jid = 0;
    job->state = UNDEF;
    job->cmdline[0] = '\0';
}

/* initjobs - Initialize the job list */
void initjobs(struct job_t *jobs) {
    int i;

    for (i = 0; i < MAXJOBS; i++)
	clearjob(&jobs[i]);
}

/* maxjid - Returns largest allocated job ID */
int maxjid(struct job_t *jobs)
{
    int i, max=0;

    for (i = 0; i < MAXJOBS; i++)
	if (jobs[i].jid > max)
	    max = jobs[i].jid;
    return max;
}

/* addjob - Add a job to the job list */
int addjob(struct job_t *jobs, pid_t pid, int state, char *cmdline)
{
    int i;

    if (pid < 1)
	return 0;

    for (i = 0; i < MAXJOBS; i++) {
	if (jobs[i].pid == 0) {
	    jobs[i].pid = pid;
	    jobs[i].state = state;
	    jobs[i].jid = nextjid++;
	    if (nextjid > MAXJOBS)
		nextjid = 1;
	    strcpy(jobs[i].cmdline, cmdline);
  	    if(verbose){
	        printf("Added job [%d] %d %s\n", jobs[i].jid, jobs[i].pid, jobs[i].cmdline);
            }
            return 1;
	}
    }
    printf("Tried to create too many jobs\n");
    return 0;
}

/* deletejob - Delete a job whose PID=pid from the job list */
int deletejob(struct job_t *jobs, pid_t pid)
{
    int i;

    if (pid < 1)
	return 0;

    for (i = 0; i < MAXJOBS; i++) {
	if (jobs[i].pid == pid) {
	    clearjob(&jobs[i]);
	    nextjid = maxjid(jobs)+1;
	    return 1;
	}
    }
    return 0;
}

/* fgpid - Return PID of current foreground job, 0 if no such job */
pid_t fgpid(struct job_t *jobs) {
    int i;

    for (i = 0; i < MAXJOBS; i++)
	if (jobs[i].state == FG)
	    return jobs[i].pid;
    return 0;
}

/* getjobpid  - Find a job (by PID) on the job list */
struct job_t *getjobpid(struct job_t *jobs, pid_t pid) {
    int i;

    if (pid < 1)
	return NULL;
    for (i = 0; i < MAXJOBS; i++)
	if (jobs[i].pid == pid)
	    return &jobs[i];
    return NULL;
}

/* getjobjid  - Find a job (by JID) on the job list */
struct job_t *getjobjid(struct job_t *jobs, int jid)
{
    int i;

    if (jid < 1)
	return NULL;
    for (i = 0; i < MAXJOBS; i++)
	if (jobs[i].jid == jid)
	    return &jobs[i];
    return NULL;
}

/* pid2jid - Map process ID to job ID */
int pid2jid(pid_t pid)
{
    int i;

    if (pid < 1)
	return 0;
    for (i = 0; i < MAXJOBS; i++)
	if (jobs[i].pid == pid) {
            return jobs[i].jid;
        }
    return 0;
}

/* listjobs - Print the job list */
void listjobs(struct job_t *jobs)
{
    int i;

    for (i = 0; i < MAXJOBS; i++) {
	if (jobs[i].pid != 0) {
	    printf("[%d] (%d) ", jobs[i].jid, jobs[i].pid);
	    switch (jobs[i].state) {
		case BG:
		    printf("Running ");
		    break;
		case FG:
		    printf("Foreground ");
		    break;
		case ST:
		    printf("Stopped ");
		    break;
	    default:
		    printf("listjobs: Internal error: job[%d].state=%d ",
			   i, jobs[i].state);
	    }
	    printf("%s", jobs[i].cmdline);
	}
    }
}
/**********
 * end job list helper routines
 **********/


/*********
 * Other helper routines
 *********/

/*
 * usage - print a help message
 */
void usage(void)
{
    printf("Usage: shell [-hvp]\n");
    printf("   -h   print this message\n");
    printf("   -v   print additional diagnostic information\n");
    printf("   -p   do not emit a command prompt\n");
    exit(1);
}

/*
 * unix_error - unix-style error routine
 */
void unix_error(char *msg)
{
    fprintf(stdout, "%s: %s\n", msg, strerror(errno));
    exit(1);
}

/*
 * app_error - application-style error routine
 */
void app_error(char *msg)
{
    fprintf(stdout, "%s\n", msg);
    exit(1);
}

/*
 * Signal - wrapper for the sigaction function
 */
handler_t *Signal(int signum, handler_t *handler)
{
    struct sigaction action, old_action;

    action.sa_handler = handler;
    sigemptyset(&action.sa_mask); /* block sigs of type being handled */
    action.sa_flags = SA_RESTART; /* restart syscalls if possible */

    if (sigaction(signum, &action, &old_action) < 0)
	unix_error("Signal error");
    return (old_action.sa_handler);
}

/*
 * sigquit_handler - The driver program can gracefully terminate the
 *    child shell by sending it a SIGQUIT signal.
 */
void sigquit_handler(int sig)
{
    printf("Terminating after receipt of SIGQUIT signal\n");
    exit(1);
}




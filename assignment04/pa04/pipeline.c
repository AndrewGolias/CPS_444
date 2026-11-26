#define _POSIX_C_SOURCE 200809L

#include "pipeline.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

// close and report error
static int close_descriptor(int *fd, const char *description) {
       int result;

       if (*fd == -1) {
              return 0;
       }
       result = close(*fd);
       *fd = -1;
       if (result == -1) {
              perror(description);
              return -1;
       }
       return 0;
}

// close child descriptor at end of lifecycle
static void child_close(int fd, const char *description) {
       if (fd != -1 && close(fd) == -1) {
              perror(description);
              _exit(126);   // do no flush stdio 
       }
}

static void run_sort_child(int client_fd, int listener_fd, int pipe_fd[2]) {
       char *const arguments[] = {"sort", NULL};

       if (dup2(client_fd, STDIN_FILENO) == -1) {
              perror("dup2(sort stdin)");
              _exit(126);
       }
       if (dup2(pipe_fd[1], STDOUT_FILENO) == -1) {
              perror("dup2(sort stdout)");
              _exit(126);
       }

       child_close(pipe_fd[0], "close(sort pipe read end)");
       child_close(pipe_fd[1], "close(sort pipe write end)");
       child_close(client_fd, "close(sort original client socket)");
       child_close(listener_fd, "close(sort listener socket)");

       execvp("sort", arguments);
       perror("execvp(sort)");
       _exit(127);
}

static void run_uniq_child(int client_fd, int listener_fd, int pipe_fd[2]) {
       char *const arguments[] = {"uniq", "-c", NULL};

       if (dup2(pipe_fd[0], STDIN_FILENO) == -1) {
              perror("dup2(uniq stdin)");
              _exit(126);
       }
       if (dup2(client_fd, STDOUT_FILENO) == -1) {
              perror("dup2(uniq stdout)");
              _exit(126);
       }

       child_close(pipe_fd[0], "close(uniq pipe read end)");
       child_close(pipe_fd[1], "close(uniq pipe write end)");
       child_close(client_fd, "close(uniq original client socket)");
       child_close(listener_fd, "close(uniq listener socket)");

       execvp("uniq", arguments);
       perror("execvp(uniq)");
       _exit(127);
}

static int wait_for_child(pid_t child_pid, const char *child_name) {
       int status;
       pid_t result;

       do {
              result = waitpid(child_pid, &status, 0);
       } while (result == -1 && errno == EINTR);

       if (result == -1) {
              perror("waitpid");
              return -1;
       }
       if (WIFEXITED(status)) {
              int child_status = WEXITSTATUS(status);
              if (child_status == 0) {
                     return 0;
              }
              fprintf(stderr, "%s child exited with status %d\n",
                     child_name, child_status);
              return -1;
       }
       if (WIFSIGNALED(status)) {
              fprintf(stderr, "%s child terminated by signal %d\n",
                     child_name, WTERMSIG(status));
              return -1;
       }

       fprintf(stderr, "%s child ended in an unexpected state\n", child_name);
       return -1;
}

// stop and reap fork is second fork fails so child doesn't become a zombie
static int stop_and_reap(pid_t child_pid) {
       int result = 0;
       if (kill(child_pid, SIGTERM) == -1 && errno != ESRCH) {
              perror("kill(pipeline child)");
              result = -1;
       }
       if (wait_for_child(child_pid, "sort") == -1) {
              result = -1;
       }
       return result;
}

int run_pipeline(int client_fd, int listener_fd) {
       int pipe_fd[2] = {-1, -1};
       pid_t sort_pid = -1;
       pid_t uniq_pid;
       int result = 0;

       if (pipe(pipe_fd) == -1) {
              perror("pipe");
              (void)close_descriptor(&client_fd, "close(client socket)");
              return -1;
       }

       sort_pid = fork();
       if (sort_pid == -1) {
              perror("fork(sort)");
              result = -1;
              goto cleanup_without_children;
       }
       if (sort_pid == 0) {
              run_sort_child(client_fd, listener_fd, pipe_fd);
              _exit(127);
       }

       uniq_pid = fork();
       if (uniq_pid == -1) {
              perror("fork(uniq)");
              result = -1;

              // drop parents pipe references before stopping the first stage
              if (close_descriptor(&pipe_fd[0], "close(parent pipe read end)") == -1) {
                     result = -1;
              }
              if (close_descriptor(&pipe_fd[1], "close(parent pipe write end)") == -1) {
                     result = -1;
              }
              if (close_descriptor(&client_fd, "close(parent client socket)") == -1) {
                     result = -1;
              }
              if (stop_and_reap(sort_pid) == -1) {
                     result = -1;
              }
              return result;
       }
       if (uniq_pid == 0) {
              run_uniq_child(client_fd, listener_fd, pipe_fd);
              _exit(127);
       }

       if (close_descriptor(&pipe_fd[0], "close(parent pipe read end)") == -1) {
              result = -1;
       }
       if (close_descriptor(&pipe_fd[1], "close(parent pipe write end)") == -1) {
              result = -1;
       }
       if (close_descriptor(&client_fd, "close(parent client socket)") == -1) {
              result = -1;
       }

       // reap both children
       if (wait_for_child(sort_pid, "sort") == -1) {
              result = -1;
       }
       if (wait_for_child(uniq_pid, "uniq -c") == -1) {
              result = -1;
       }
       return result;

cleanup_without_children:
       if (close_descriptor(&pipe_fd[0], "close(pipe read end)") == -1) {
              result = -1;
       }
       if (close_descriptor(&pipe_fd[1], "close(pipe write end)") == -1) {
              result = -1;
       }
       if (close_descriptor(&client_fd, "close(client socket)") == -1) {
              result = -1;
       }
       return result;
}

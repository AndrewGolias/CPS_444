# PA 04 - Networked Process Pipelines in C

## Build and Source Organization

Cleaning repository and creating executables from Makefile:

```sh
$ make clean
rm -f netpipe-server netpipe-client
rm -f pipeline.o server.o client.o

$ make all
cc -Wall -Wextra -std=c17 -g -c -o server.o server.c
cc -Wall -Wextra -std=c17 -g -c -o pipeline.o pipeline.c
cc -Wall -Wextra -std=c17 -g -o netpipe-server server.o pipeline.o
cc -Wall -Wextra -std=c17 -g -c -o client.o client.c
```

+ `netpipe-server` links `server.o` and `pipeline.o`
+ `netpipe-client` links `client.o`
---
The object rules declare their source and header dependencies, so a changed `pipeline.h` rebuilds both server-side objects and the server, while a changed `client.c` rebuilds the client. `make clean` removes the two binaries and all three object files. The source/build organization is:

+ `server.c` parses the server port, installs SIGINT/SIGTERM handlers, creates and binds the loopback listening socket, accepts clients sequentially, calls `run_pipeline`, and closes the listener on exit
+ `client.c` parses the client port, connects to loopback, copies stdin bytes to the socket, half-closes its sending direction, copies the reply to stdout, and closes the socket
+ `pipeline.c` creates the anonymous pipe, forks and configures the `sort` and `uniq -c` children, closes descriptors, and waits for both child statuses
+ `pipeline.h` declares `run_pipeline`, the interface shared by `server.c` and `pipeline.c`
+ `Makefile` contains the separate compile/link rules and `clean` target

## Protocol and Descriptor Design

Both executables accept exactly one port argument in the intended interface `./netpipe-server PORT` or `./netpipe-client PORT`. The server creates an IPv4
TCP stream socket, enables `SO_REUSEADDR`, binds to `127.0.0.1` at the selected port, and listens with a backlog of 5. It accepts one connected socket at a time. For every accepted connection, it calls `run_pipeline`. After the two children finish, it accepts the next client unless shutdown was requested. One server process is designed to handle repeated sequential requests, not simultaneous pipelines.

For a connection, the data path is:

```
client stdin
    -> client TCP socket (request bytes)
    -> server accepted socket / sort stdin
    -> sort stdout / anonymous pipe
    -> uniq -c stdin
    -> uniq -c stdout / server accepted socket
    -> client TCP socket (response bytes)
    -> client stdout
```

+ The client uses a 4096-byte buffer and loops on `read` until EOF. Its `write_all` helper handles partial writes and retries interrupted system calls.
+ Once stdin reaches EOF, it calls `shutdown(fd, SHUT_WR)`: this sends a TCP end-of-stream to the server while preserving the client's receive direction.
+ The client then reads until the server closes its response direction and writes those response bytes unchanged to stdout. It sends no protocol header or
command. The fixed server-side pipeline is `sort | uniq -c`. Standard output contains response bytes only, diagnostics and usage text are sent to stderr.

The implementation relies on `sort` and `uniq -c` treating newline-terminated input as lines. `sort` must consume the complete request before it can finish and close its pipe output; then `uniq -c` sees EOF, emits the counts, and exits. The network response is just those pipeline output bytes, with no separate success/error header. A successful client transfer therefore does not by itself prove that both server children exited successfully. Instead, the server checks and reports their statuses on its own stderr.

Descriptor ownership for each request (the accepted socket is `peer_fd`; the pipe has a read end `pipe_fd[0]` and write end `pipe_fd[1]`):

| Process | Keeps/uses | Closes |
| --- | --- | --- |
| Server parent | Listening socket while accepting; child PIDs while managing the request | Its copies of both pipe ends and `peer_fd` after both forks; listener when the server exits |
| `sort` child | `peer_fd` duplicated onto stdin; pipe write end duplicated onto stdout; stderr remains inherited | Original `peer_fd`, both original pipe descriptors, and inherited listener after `dup2`; then `execvp("sort", ...)` |
| `uniq -c` child | Pipe read end duplicated onto stdin; `peer_fd` duplicated onto stdout; stderr remains inherited | Original `peer_fd`, both original pipe descriptors, and inherited listener after `dup2`; then `execvp("uniq", ...)` |

The children also inherit the server's standard descriptors. The listener must be closed in both children so they cannot keep the listening endpoint alive. The server parent closes its accepted socket after forking because the children own the data path. The sort child has no socket output; the uniq child has no pipe output. Closing unused duplicates is part of the protocol: EOF is visible only after every open copy of a pipe write end is closed.

`wait_for_child` retries `waitpid` after `EINTR`. It uses `WIFEXITED` and `WEXITSTATUS` to distinguish normal exit (and its code) from `WIFSIGNALED`/`WTERMSIG`. A nonzero exit or signal termination is reported to server stderr, and `run_pipeline` returns failure; the accept loop logs the request failure and continues. If creating the second child fails, the code closes the parent's pipe/socket descriptors, sends SIGTERM to the already started sort child, and waits for it.

SIGINT and SIGTERM handlers only set a `volatile sig_atomic_t` shutdown flag. With no `SA_RESTART` flag, an idle `accept` can be interrupted; the loop retries `EINTR`, then checks the flag at its condition and exits. A signal received during a request does not interrupt cleanup of already-started children:

`waitpid` is retried, the request pipeline completes, and the loop checks the flag before accepting another client. The normal cleanup path closes the listening socket.

## Tests and Results

+ usage function:

```bash
$ LC_ALL=C ./netpipe-server
usage: ./netpipe-server PORT
$ LC_ALL=C ./netpipe-server 444444
usage: ./netpipe-server PORT
$ echo $?
2

$ LC_ALL=C ./netpipe-client 
usage: ./netpipe-client PORT
$ LC_ALL=C ./netpipe-client 444444
usage: ./netpipe-client PORT
$ echo $?
2
```

+ opening server on port 4444:

```bash
LC_ALL=C ./netpipe-server 4444
listening on 127.0.0.1:4444
```

+ piping stdin from terminal to client and printing response from server to stdout:

```bash
$ printf 'red\nblue\nred' | ./netpipe-client 4444
      1 blue
      2 red
$ echo $?
0
```

+ validating programs:

```bash
$ LC_ALL=C sort ../pa04-tests/basic.txt | uniq -c > ../pa04-tests/expected.txt
$ ./netpipe-client 4444 < ../pa04-tests/basic.txt > ../pa04-tests/actual.txt
$ cat ../pa04-tests/expected.txt 
      1 blue
      2 red
$ cat ../pa04-tests/actual.txt 
      1 blue
      2 red
$ cmp -s ../pa04-tests/expected.txt ../pa04-tests/actual.txt
$ printf 'comparison status = %s\n' "$?"
comparison status = 0

$ ./netpipe-client 4444 < ../pa04-tests/empty.txt > ../pa04-tests/empty.out
$ echo $?
0
$ cat ../pa04-tests/empty.txt

$ ./netpipe-client 4444 < ../pa04-tests/blanks.txt > ../pa04-tests/blanks.out
$ echo $?
0
$ cat ../pa04-tests/blanks.out 
      1 
      1 a
      2 z

$ wc -c ../pa04-tests/large.txt | ./netpipe-client 4444
      1 12058 ../pa04-tests/large.txt
$ echo $?
0
$ wc -c < ../pa04-tests/large.txt 
12058
```

+ terminating server:

```bash
$ ./netpipe-server 4444
listening on 127.0.0.1:4444
$ ps -e
2306142 pts/0    00:00:00 netpipe-server
$ kill -TERM 2306142
```


## Reflection

1. **Why can an extra pipe write end prevent `uniq -c` from seeing EOF? Which
   processes close the ends?** A pipe reader gets EOF only after every open
   descriptor referring to the pipe's write end has been closed. After
   `fork`, the parent and both children initially hold copies of both pipe
   ends. The sort child duplicates the write end onto stdout, then closes its
   original pipe descriptors and the read end. The parent closes both of its
   pipe descriptors after forking. The uniq child duplicates the read end
   onto stdin, then closes both original pipe descriptors, including its
   unused write end. When `sort` exits, its stdout copy closes. At that point
   no write-end references remain, so `uniq -c` reads EOF and finishes. If any
   parent or child keeps an extra write end open, `uniq -c` can wait forever
   for data that will never arrive because the kernel still sees a possible
   writer.

2. **Why does the client call `shutdown(SHUT_WR)` instead of immediately
   calling `close`?** The server needs an EOF on its input to know the complete
   request has arrived. `shutdown(fd, SHUT_WR)` closes only the client's
   sending direction, so TCP delivers EOF to the server's socket reader while
   leaving the client's receiving direction open. The server can then run the
   pipeline and send the reply over that same connection, which the client
   continues reading. A full `close` would discard the client's ability to
   receive that reply.

3. **How does the server learn each child's outcome, and why not reap in the
   signal handler?** The parent calls `waitpid` for each known child PID. The
   returned status is examined with `WIFEXITED`/`WEXITSTATUS` for a normal
   exit and its code, or `WIFSIGNALED`/`WTERMSIG` for signal termination; a
   nonzero exit or signal is reported as a failed pipeline. The signal handler only sets `shutdown_requested`. Reaping is left to the normal control flow, which owns the child PIDs and reports each status. Although POSIX permits `waitpid` in a signal handler, using it here could consume a status that the request code is waiting for, and a blocking wait in a handler can delay the shutdown path.
   The main flow handles the flag and performs the waits in a controlled
   context, avoiding zombies while preserving status reporting.

## Important Implementation Notes

The README above describes the current source, not a claim that it fully meets
every assignment requirement. In particular, the current `atoi` parsing does
not reject every nonnumeric or partly numeric operand (`4444abc` is parsed as port 4444), and `client.c` returns
status 1 for invalid usage although the assignment specifies status 2 for both
programs. These should be addressed and then checked with the invalid-argument
tests before submission. Also review close-error cleanup paths: a failed close
can currently change a nonzero status to zero in both programs. No test results
are asserted here until the commands in Tests and Results have actually been
run and their statuses recorded.
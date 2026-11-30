# PA 04 - Networked Process Pipelines in C

## Build and Source Organization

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

> `netpipe-server` links `server.o` and `pipeline.o`

> `netpipe-client` links `client.o`

+ `server.c` - Validates the port, creates the loopback listener, accepts clients sequentially, handles SIGINT/SIGTERM, and closes the listener
+ `client.c` - Connects to loopback, copies stdin to the socket, half-closes its sending direction, copies the reply to stdout, and closes the socket
+ `pipeline.c` - Creates the pipe, forks/configures `sort` and `uniq -c`, closes descriptors, and checks/reaps both children
+ `pipeline.h` - Declares the `run_pipeline` interface used by the server
+ `Makefile` - Builds separate server/client executables from object files and removes generated files with `make clean`

The Makefile uses `-Wall -Wextra -std=c17 -g`; the server links `server.o` and `pipeline.o`, while the client links `client.o`. Both programs accept one port consisting only of decimal digits, from 1024 through 65535. They use `strtol` with full-string and range checks; invalid usage prints to stderr and exits 2. The server binds to `127.0.0.1`, enables `SO_REUSEADDR`, and listens with backlog 5.

## Protocol and Descriptor Design

One connection carries one request:

```text
client stdin -> TCP -> sort stdin
sort stdout -> anonymous pipe -> uniq -c stdin
uniq -c stdout -> TCP -> client stdout
```

Requests are newline-delimited text; the server does not add a header or interpret client input as a command. The client transfers bytes in 4096-byte chunks, handling partial writes and `EINTR`. When stdin reaches EOF, it calls `shutdown(fd, SHUT_WR)`: the server sees request EOF while the client can still receive the result. The server runs the fixed `sort | uniq -c` pipeline, returns its output bytes without a header, waits for both children, then accepts another client. It handles one client at a time. Client output is reserved for response bytes; usage and error messages go to stderr. The server's startup message also goes to stderr.

| Process | Uses | Closes after `dup2`/fork |
| --- | --- | --- |
| Server parent | Listening socket and child PIDs | Its copies of both pipe ends and the accepted client socket; listener on shutdown |
| `sort` child | Client socket as stdin; pipe write end as stdout | Original client socket, both original pipe ends, and listener |
| `uniq -c` child | Pipe read end as stdin; client socket as stdout | Original client socket, both original pipe ends (including the unused write end), and listener |

Closing every extra pipe write end lets `uniq -c` observe EOF after `sort` exits. Children inherit stderr for diagnostics. The server uses `waitpid`; `WIFEXITED`/`WEXITSTATUS` identify normal exit and its code, while `WIFSIGNALED`/`WTERMSIG` identify signal termination. Failures are reported to server stderr and the accept loop continues if the listener remains usable. SIGINT/SIGTERM handlers only set a `volatile sig_atomic_t` flag. An idle interrupted `accept` exits through cleanup; a signal during a request lets the server finish waiting for its children and then stop accepting clients.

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

1. A pipe reader sees EOF only after every descriptor for its write end is closed. The parent closes both ends after forking, the `sort` child closes its unused read end, and the `uniq -c` child closes its unused write end. When `sort` exits, its stdout copy closes too, allowing `uniq -c` to finish. If any parent or child keeps and extra write end open, `uniq -c` will wait until it is closed (possibly forever) for data from a writer.

2. The server needs an EOF sent to its input to know when the complete request has arrived. `shutdown(SHUT_WR)` sends EOF to the server in the client's sending direction, keeping the client's receive direction open. The server can then run the pipeline and complete the request to return the result on the same connection. A full `close` would discard the client's ability to receive the reply, forcing a new connection to be opened.

3. The parent waits for each child with `waitpid` and interprets the status with `WIFEXITED`, `WEXITSTATUS`, `WIFSIGNALED`, and `WTERMSIG`. The signal handler only sets the shutdown request flag. Reaping is left to the normal control flow, which owns the child PIDs and reports each status. The flow handles the flag and performs the waits in a single instance, preventing zombines or a race with the request's waits.
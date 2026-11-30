REQUIRED TESTS:

1. Basic result: Compare basic.txt with local sort | uniq -c using cmp.
2. Empty and blank lines: Test empty.txt and blanks.txt. Distinguish an empty stream from a
stream containing an empty line.
3. Multiple reads: Test large.txt and demonstrate that its size exceeds a single client I/O buffer.
4. Repeated clients: Make at least three sequential connections to one server process. Each must
receive the correct result, and the server must remain available afterward.
5. Invalid usage and connection errors: Test missing and malformed port arguments for both
programs. Test the client with no server listening on the selected port. Record exit status and
show that error text goes to stderr, not stdout.
6. Shutdown: Send SIGTERM to the server PID while it is waiting for a new client. Verify that the
server stops, closes the listener, exits with status 0, and leaves no child processes unreaped. Also
test SIGINT while idle.

# PA 04 - Networked Process Pipelines in C

## Build and Source Organization
responsibilities of each source file and evidence for clean, incremental builds.

## Protocol and Descriptor Design
one connection’s data flow and a description of descriptors retained/closed by the server parent, sort child, and uniq child.

## Tests and Results
reproducible evidence covering all six required test categories, including actual exit statuses.

## Reflection

1. Why can keeping an extra pipe write end open prevent uniq -c from reaching EOF, even after
sort finishes? Identify which processes must close which ends.
2. Why does the client call shutdown(SHUT_WR) instead of immediately calling close? Explain both
the server’s EOF and the client’s ability to receive a response.
3. How does the server learn whether a child finished normally, returned a nonzero status, or died
because of a signal? Why should the signal handler itself not reap the child?
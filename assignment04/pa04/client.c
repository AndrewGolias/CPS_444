#define _POSIX_C_SOURCE 200809L
#define IO_BUFFER_SIZE 4096

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static void usage(void) {
	fprintf(stderr, "usage: ./netpipe-client PORT\n");
}

static int write_all(int fd, const void *buffer, size_t length, const char *description) {
	size_t written = 0;

	while (written < length) {
		ssize_t n = write(fd, buffer + written, length - written);
		if (n == -1) {
			if (errno == EINTR) {
				continue; // retry on interrupt
			}
			perror(description);
			return -1;
		}
		if (n == 0) {
			fprintf(stderr, "%s returned 0 with bytes remaining %s\n", description);
			return -1;
		}
		written += (size_t)n;
	}
	return 0;
}

// ignore SIGPIPE signals to avoid crashing when writing to a closed socket
static int ignore_sigpipe(void) {
	struct sigaction action = {0};
	action.sa_handler = SIG_IGN;
	if (sigemptyset(&action.sa_mask) == -1) {
		perror("sigemptyset");
		return -1;
	}
	if (sigaction(SIGPIPE, &action, NULL) == -1) {
		perror("sigaction(SIGPIPE)");
		return -1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	int exit_status = 1;
	if (argc != 2) {
		usage();
		return 2;
	}
	int port = atoi(argv[1]);
	if (port < 1024 || port > 65535) {
		usage();
		return 2;
	}
	if (ignore_sigpipe() == -1) {
		return 1;
	}

	char buffer[IO_BUFFER_SIZE];
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd == -1) {
		perror("socket");
		goto cleanup;
	}

	struct sockaddr_in addr = {0};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (connect(fd, (struct sockaddr *)&addr, sizeof addr) == -1) {
		perror("connect");
		goto cleanup;
	}

	// send stdin to server as byte stream
	for (;;) {
		ssize_t n = read(STDIN_FILENO, buffer, sizeof buffer);
		if (n == 0) {
			break; // EOF reached stop reading
		}
		if (n == -1) {
			if (errno == EINTR) {
				continue; // retry on interrupt
			}
			perror("read(stdin)");
			goto cleanup;
		}
		if (write_all(fd, buffer, (size_t)n, "write(socket)") == -1) {
			goto cleanup;
		}
	}

	if (shutdown(fd, SHUT_WR) == -1) {
		perror("shutdown(SHUT_WR)");
		goto cleanup;
	}

	// return response bytes
	for (;;) {
		ssize_t n = read(fd, buffer, sizeof buffer);
		if (n == 0) {
			break; // EOF reached stop reading
		}
		if (n == -1) {
			if (errno == EINTR) {
				continue; // retry on interrupt
			}
			perror("read(socket)");
			goto cleanup;
		}
		if (write_all(STDOUT_FILENO, buffer, (size_t)n, "write(stdout)") == -1) {
			goto cleanup;
		}
	}
	exit_status = 0;

cleanup:
	if (fd != -1 && close(fd) == -1) {
		perror("close(socket)");
		exit_status = (exit_status == 0) ? 1 : 0;
	}
	return exit_status;
}

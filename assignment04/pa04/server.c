#define _POSIX_C_SOURCE 200809L

#include "pipeline.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdint.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdlib.h>

// records request for later cleanup
static volatile sig_atomic_t shutdown_requested = 0;

static void usage(void) {
	fprintf(stderr, "usage: ./netpipe-server PORT\n");
}

static void request_shutdown(int sigNo) {
	(void)sigNo;
	shutdown_requested = 1;
}

static int install_signal_handlers(void) {
	struct sigaction action = {0};
	action.sa_handler = request_shutdown;
	action.sa_flags = 0;
	
	if (sigemptyset(&action.sa_mask) == -1) {
		perror("sigempytset");
		return -1;
	}
	if (sigaction(SIGINT, &action, NULL) == -1) {
		perror("sigaction(SIGINT)");
		return -1;
	}
	if (sigaction(SIGTERM, &action, NULL) == -1) {
		perror("sigaction(SIGTERM)");
		return -1;
	}
	return 0;
}

int main(int argc, char **argv)
{
	int exit_status = 1;
	 
	// command line parser to specify 1 port number
	if (argc != 2) {
		usage();
		return 2;
	}
	int port = atoi(argv[1]);
	if (port < 1024 || port > 65535) {
		usage();
		return 2;
	}
	
	if (install_signal_handlers() == -1) {
		return 1;
	}

	int listener_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (listener_fd == -1) {
		perror("socket");
		goto cleanup;
	}

	int reuse = 1;
	if (setsockopt(listener_fd, SOL_SOCKET, SO_REUSEADDR,
		           &reuse, sizeof reuse) == -1) {
		perror("setsockopt(SO_REUSE)");
		goto cleanup;
	}
	
	struct sockaddr_in addr = {0};
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);
	addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	
	if (bind(listener_fd, (struct sockaddr *)&addr, sizeof addr) == -1) {
		perror("bind");
		goto cleanup;
	}
	if (listen(listener_fd, 5) == -1) {
		perror("listen");
		goto cleanup;
	}
	
	fprintf(stdout, "listening on 127.0.0.1:%d\n", port);
	fflush(stdout);
	exit_status = 0;
	
	while (!shutdown_requested) {
		int peer_fd = accept(listener_fd, NULL, NULL);
		if (peer_fd == -1) {
			if (errno == EINTR) {
				continue;	// retry
			}
			perror("accept");
			exit_status = 1;
			break;
		}
		if (run_pipeline(peer_fd, listener_fd) == -1) {
			fprintf(stderr, "pipeline request failed; continuing to accept clients\n");
		}
	}
	
// handle shutdowns arriving during the request before exiting
cleanup:
	if (listener_fd != -1 && close(listener_fd) == -1) {
		perror("close(listener)");
		exit_status = (exit_status == 0) ? 1 : 0;
	}
	return exit_status;
}

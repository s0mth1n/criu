#include "criu.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/wait.h>

static volatile sig_atomic_t got_signal;

static void handler(int sig)
{
	got_signal = 1;
}

/*
 * Act as the CRIU service worker: signal the caller while it waits for
 * the response, answer a VERSION request, then keep signalling the caller
 * while it waits for this process to exit. The caller reaches waitpid()
 * right after the response, so repeating the signal makes sure at least
 * one of them arrives while it is waiting.
 */
static int swrk(int fd)
{
	unsigned char buf[4096];
	CriuResp resp = CRIU_RESP__INIT;
	CriuVersion version = CRIU_VERSION__INIT;
	size_t len;
	int i;

	if (recv(fd, buf, sizeof(buf), 0) < 0)
		return 1;

	for (i = 0; i < 10; i++) {
		usleep(20000);
		kill(getppid(), SIGUSR1);
	}

	version.major_number = 4;
	version.minor_number = 3;
	resp.type = CRIU_REQ_TYPE__VERSION;
	resp.success = true;
	resp.version = &version;

	len = criu_resp__get_packed_size(&resp);
	if (len > sizeof(buf))
		return 1;
	criu_resp__pack(&resp, buf);
	if (send(fd, buf, len, 0) != (ssize_t)len)
		return 1;

	for (i = 0; i < 10; i++) {
		usleep(20000);
		kill(getppid(), SIGUSR1);
	}
	usleep(100000);
	return 0;
}

int main(int argc, char *argv[])
{
	struct sigaction sa = { .sa_handler = handler };
	criu_opts *opts = NULL;
	int ret;

	if (argc == 3 && !strcmp(argv[1], "swrk"))
		return swrk(atoi(argv[2]));

	/*
	 * Without SA_RESTART, a signal during waiting for the response or
	 * during waitpid() fails the call with EINTR.
	 */
	sigemptyset(&sa.sa_mask);
	if (sigaction(SIGUSR1, &sa, NULL)) {
		perror("Can't set SIGUSR1 handler");
		return 1;
	}

	if (criu_local_init_opts(&opts) || criu_local_set_service_binary(opts, argv[0])) {
		fprintf(stderr, "Can't initialize libcriu\n");
		return 1;
	}

	ret = criu_local_get_version(opts);
	criu_local_free_opts(opts);
	if (ret != 40300) {
		fprintf(stderr, "Unexpected version %d\n", ret);
		return 1;
	}

	if (!got_signal) {
		fprintf(stderr, "The worker did not interrupt the wait\n");
		return 1;
	}

	/* The worker must already be reaped by libcriu. */
	if (waitpid(-1, NULL, 0) != -1 || errno != ECHILD) {
		fprintf(stderr, "libcriu left the worker unreaped\n");
		return 1;
	}

	printf("PASS\n");
	return 0;
}

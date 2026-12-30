#include <sys/time.h>

#include "zdtmtst.h"

const char *test_doc = "Check that stopped CPU-time itimers with an interval stay stopped";
const char *test_author = "B Srinivas Reddy <sriniv4sreddy@gmail.com>";

#define INTERVAL 1000

int main(int argc, char **argv)
{
	int which[] = { ITIMER_VIRTUAL, ITIMER_PROF };
	struct itimerval stopped = { .it_interval = { .tv_sec = INTERVAL } }, cur;
	int i;

	test_init(argc, argv);

	/* A zero value stops a timer, but its interval is kept */
	for (i = 0; i < ARRAY_SIZE(which); i++) {
		if (setitimer(which[i], &stopped, NULL)) {
			pr_perror("Unable to set timer %d", which[i]);
			return 1;
		}
	}

	test_daemon();
	test_waitsig();

	for (i = 0; i < ARRAY_SIZE(which); i++) {
		if (getitimer(which[i], &cur)) {
			pr_perror("Unable to get timer %d", which[i]);
			return 1;
		}
		if (cur.it_value.tv_sec || cur.it_value.tv_usec) {
			fail("Timer %d is running after restore", which[i]);
			return 1;
		}
		if (cur.it_interval.tv_sec != INTERVAL || cur.it_interval.tv_usec) {
			fail("Timer %d interval is %ld sec after restore", which[i], (long)cur.it_interval.tv_sec);
			return 1;
		}
	}

	pass();
	return 0;
}

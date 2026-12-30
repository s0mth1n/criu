#include <string.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/msg.h>

#include "zdtmtst.h"
#include "sysctl.h"

const char *test_doc = "Check the size of message queues and messages larger than 8192 bytes";
const char *test_author = "B Srinivas Reddy <sriniv4sreddy@gmail.com>";

#define BIG_MSG	  20000
#define SMALL_MSG 2000

static struct {
	long mtype;
	char mtext[BIG_MSG];
} buf;

/* A queue with one message and the given size */
static int make_queue(size_t msg_size, unsigned long qbytes)
{
	struct msqid_ds ds;
	int id;

	id = msgget(IPC_PRIVATE, 0600);
	if (id < 0) {
		pr_perror("Unable to create a queue");
		return -1;
	}

	buf.mtype = 1;
	memset(buf.mtext, 'z', msg_size);
	if (msgsnd(id, &buf, msg_size, IPC_NOWAIT)) {
		pr_perror("Unable to send a message");
		goto err;
	}

	if (msgctl(id, IPC_STAT, &ds)) {
		pr_perror("Unable to get the queue");
		goto err;
	}
	ds.msg_qbytes = qbytes;
	if (msgctl(id, IPC_SET, &ds)) {
		pr_perror("Unable to set the queue size");
		goto err;
	}

	return id;
err:
	msgctl(id, IPC_RMID, NULL);
	return -1;
}

static int check_queue(int id, size_t msg_size, unsigned long qbytes)
{
	struct msqid_ds ds;
	size_t i;

	if (msgctl(id, IPC_STAT, &ds)) {
		fail("Unable to get queue %d", id);
		return -1;
	}
	if (ds.msg_qbytes != qbytes) {
		fail("Size of queue %d is %lu instead of %lu", id, (unsigned long)ds.msg_qbytes, qbytes);
		return -1;
	}

	memset(&buf, 0, sizeof(buf));
	if (msgrcv(id, &buf, sizeof(buf.mtext), 0, IPC_NOWAIT) != msg_size) {
		fail("Unable to receive the message of queue %d", id);
		return -1;
	}
	for (i = 0; i < msg_size; i++) {
		if (buf.mtext[i] != 'z') {
			fail("The message of queue %d is corrupted", id);
			return -1;
		}
	}

	return 0;
}

int main(int argc, char **argv)
{
	int big, shrunk, ret = 1;

	test_init(argc, argv);

	/* Older kernels don't let the root of a user namespace change these */
	if (access("/proc/sys/kernel/msgmax", W_OK)) {
		skip("Unable to change the IPC sysctls");
		test_daemon();
		test_waitsig();
		pass();
		return 0;
	}

	/* The test has its own IPC namespace */
	if (sysctl_write_str("/proc/sys/kernel/msgmax", "32768") ||
	    sysctl_write_str("/proc/sys/kernel/msgmnb", "65536"))
		return 1;

	big = make_queue(BIG_MSG, 65536);
	if (big < 0)
		return 1;

	/* This queue stays larger than msgmnb */
	if (sysctl_write_str("/proc/sys/kernel/msgmnb", "16384"))
		goto out_big;

	/* The size can be lowered below what the queue already holds */
	shrunk = make_queue(SMALL_MSG, SMALL_MSG / 2);
	if (shrunk < 0)
		goto out_big;

	test_daemon();
	test_waitsig();

	if (check_queue(big, BIG_MSG, 65536) || check_queue(shrunk, SMALL_MSG, SMALL_MSG / 2))
		goto out;

	pass();
	ret = 0;
out:
	msgctl(shrunk, IPC_RMID, NULL);
out_big:
	msgctl(big, IPC_RMID, NULL);
	return ret;
}

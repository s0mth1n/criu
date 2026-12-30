#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <linux/limits.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "zdtmtst.h"

const char *test_doc = "Check that the priority of binfmt_misc entries is restored";
const char *test_author = "B Srinivas Reddy <sriniv4sreddy@gmail.com>";

#define PROG "./binfmt_misc_order.zdtm_order"
/* Links to this test, used as the interpreters of PROG */
#define FIRST  "binfmt_misc_order.zdtm_first"
#define SECOND "binfmt_misc_order.zdtm_second"

char *dirname;
TEST_OPTION(dirname, string, "binfmt_misc mount directory name", 1);

static int write_file(const char *name, const char *str)
{
	char path[PATH_MAX];
	int fd, len = strlen(str);

	ssprintf(path, "%s/%s", dirname, name);
	fd = open(path, O_WRONLY);
	if (fd < 0) {
		pr_perror("Unable to open %s", path);
		return -1;
	}
	if (write(fd, str, len) != len) {
		pr_perror("Unable to write to %s", path);
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

static int register_entry(const char *name, const char *interp)
{
	char cwd[PATH_MAX], str[PATH_MAX * 2];

	if (!getcwd(cwd, sizeof(cwd))) {
		pr_perror("Unable to get the current directory");
		return -1;
	}
	unlink(interp);
	if (symlink("binfmt_misc_order", interp)) {
		pr_perror("Unable to create %s", interp);
		return -1;
	}
	ssprintf(str, ":%s:E::zdtm_order::%s/%s:", name, cwd, interp);
	return write_file("register", str);
}

/* The exit status tells which interpreter was used */
static int run_prog(void)
{
	int pid, status;

	pid = test_fork();
	if (pid < 0) {
		pr_perror("Unable to fork");
		return -1;
	}
	if (pid == 0) {
		execl(PROG, PROG, NULL);
		_exit(127);
	}
	if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) {
		pr_perror("Unable to wait for %d", pid);
		return -1;
	}
	return WEXITSTATUS(status);
}

int main(int argc, char **argv)
{
	int fd, status, ret = 1;

	/* Run as an interpreter of PROG, argv[0] tells which entry was used */
	if (argc > 1 && strstr(argv[1], ".zdtm_order"))
		return !strstr(argv[0], SECOND);

	test_init(argc, argv);

	fd = open(PROG, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	if (fd < 0) {
		pr_perror("Unable to create %s", PROG);
		return 1;
	}
	close(fd);

	if (mkdir(dirname, 0777) || mount("none", dirname, "binfmt_misc", 0, NULL)) {
		pr_perror("Unable to mount binfmt_misc");
		return 1;
	}

	/* Both match, the one registered last wins */
	if (register_entry("zdtm_first", FIRST) || register_entry("zdtm_second", SECOND))
		return 1;

	status = run_prog();
	if (status != 0) {
		pr_err("Unexpected exit status %d\n", status);
		return 1;
	}

	test_daemon();
	test_waitsig();

	status = run_prog();
	if (status != 0) {
		fail("Exit status is %d, the older entry took over", status);
		goto out;
	}

	pass();
	ret = 0;
out:
	write_file("zdtm_first", "-1");
	write_file("zdtm_second", "-1");
	umount(dirname);
	rmdir(dirname);
	unlink(PROG);
	unlink(FIRST);
	unlink(SECOND);
	return ret;
}

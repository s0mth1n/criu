#!/usr/bin/env bash

set -o errexit
set -o nounset
set -o pipefail
set -o xtrace

source ../env.sh

if ! "$criu" check --feature uffd; then
	echo "SKIP: userfaultfd is not available"
	exit 0
fi

make clean
${CC:-cc} -o uffd-hold uffd-hold.c

./uffd-hold ready &
testpid=$!
while [ ! -e ready ] || [ ! -s holder.pid ]; do
	kill -0 $testpid
done
holder=$(cat holder.pid)

# The mapping may have pages that are not in memory yet, so the dump must
# fail instead of writing an incomplete image.
if "$criu" dump --tree=$testpid --shell-job --verbosity=4 --log-file=dump.log; then
	kill $testpid $holder
	echo "Dump of a task with a userfaultfd-registered mapping succeeded"
	echo FAIL
	exit 1
fi
grep -q "tracked by userfaultfd" dump.log

kill $testpid $holder
make clean
echo PASS

#include "runtime/posix-child.hpp"
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <sys/wait.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
using namespace starter::runtime;
using namespace std::chrono_literals;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while(false)
int main()
{
	PosixChild child;
	int status = 0;
	CHECK(child.poll(status) == ChildState::idle);
	CHECK(!child.adopt(0));
	pid_t pid = fork();
	CHECK(pid >= 0);
	if (pid == 0)
		_exit(7);
	CHECK(child.adopt(pid));
	CHECK(!child.adopt(pid));
	CHECK(child.wait_for(status, 2s) == ChildState::exited);
	CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 7);
	CHECK(child.poll(status) == ChildState::idle);
	CHECK(waitpid(pid, nullptr, WNOHANG) == -1 && errno == ECHILD);
	// A stubborn child signals readiness only after installing SIGTERM ignore.
	int fds[2];
	CHECK(pipe(fds) == 0);
	pid = fork();
	CHECK(pid >= 0);
	if (pid == 0) {
		close(fds[0]);
		signal(SIGTERM, SIG_IGN);
		if (write(fds[1], "1", 1) != 1)
			_exit(2);
		close(fds[1]);
		for (;;)
			pause();
	}
	close(fds[1]);
	CHECK(child.adopt(pid));
	char ready;
	CHECK(read(fds[0], &ready, 1) == 1);
	close(fds[0]);
	CHECK(child.wait_for(status, 20ms) == ChildState::running);
	const auto start = std::chrono::steady_clock::now();
	child.stop(30ms);
	CHECK(std::chrono::steady_clock::now() - start < 2s);
	CHECK(child.poll(status) == ChildState::idle);
	CHECK(waitpid(pid, nullptr, WNOHANG) == -1 && errno == ECHILD);
	// Loss of ownership must not signal a PID once another waiter reaps it.
	pid = fork();
	CHECK(pid >= 0);
	if (pid == 0)
		_exit(0);
	CHECK(child.adopt(pid));
	CHECK(waitpid(pid, nullptr, 0) == pid);
	CHECK(child.poll(status) == ChildState::lost);
	CHECK(child.poll(status) == ChildState::idle);
#ifdef __linux__
	// Reparent the fixture grandchild to this test process, not system init.
	CHECK(prctl(PR_SET_CHILD_SUBREAPER, 1) == 0);
	CHECK(pipe(fds) == 0);
	pid = fork();
	CHECK(pid >= 0);
	if (pid == 0) {
		close(fds[0]);
		if (setpgid(0, 0) != 0)
			_exit(3);
		const auto descendant = fork();
		if (descendant < 0)
			_exit(4);
		if (descendant == 0) {
			close(fds[1]);
			for (;;)
				pause();
		}
		if (write(fds[1], &descendant, sizeof(descendant)) != sizeof(descendant))
			_exit(5);
		_exit(0);
	}
	close(fds[1]);
	CHECK(child.adopt(pid, ChildTarget::group));
	pid_t descendant = -1;
	CHECK(read(fds[0], &descendant, sizeof(descendant)) == sizeof(descendant) && descendant > 0);
	close(fds[0]);
	siginfo_t info{};
	CHECK(waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT) == 0);
	CHECK(info.si_status == 0);
	// The leader has exited, but the still-owned group must be stopped.
	child.stop();
	CHECK(waitpid(pid, nullptr, WNOHANG) == -1 && errno == ECHILD);
	CHECK(waitpid(descendant, &status, 0) == descendant);
	CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL);
#endif
	std::puts("POSIX_CHILD_PASS exit-status ownership timeout escalation reaping");
}

#include "tests.h"
#include <fcntl.h>

static int clock_error;
static int failed_socket = -1;

static int mock_clock_gettime(clockid_t clock, struct timespec *value)
{
	if (clock_error) {
		errno = clock_error;
		return -1;
	}
	return clock_gettime(clock, value);
}

static int mock_setsockopt(int socket, int level, int option,
			  const void *value, socklen_t length)
{
	failed_socket = socket;
	errno = EACCES;
	return -1;
}

#define clock_gettime mock_clock_gettime
#define setsockopt mock_setsockopt
#include "../libfdcore/p_psm.c"
#include "../libfdcore/p_expiry.c"
#include "../libfdcore/tcp.c"
#undef setsockopt
#undef clock_gettime

int main(int argc, char *argv[])
{
	struct fd_peer peer;
	struct timespec expiry;
	struct sockaddr_in address;
	int socket = -1;
	int error;

	INIT_FD();
	memset(&peer, 0, sizeof(peer));
	peer.p_eyec = EYEC_PEER;
	fd_list_init(&peer.p_expiry, &peer);
	peer.p_hdr.info.config.pic_flags.exp = 1;
	peer.p_hdr.info.config.pic_lft = 60;
	CHECK(0, fd_p_expi_update(&peer));
	expiry = peer.p_exp_timer;

	clock_error = EIO;
	CHECK(EIO, fd_psm_next_timeout(&peer, 1, 10));
	CHECK(EIO, fd_p_expi_update(&peer));
	CHECK(expiry.tv_sec, peer.p_exp_timer.tv_sec);
	CHECK(expiry.tv_nsec, peer.p_exp_timer.tv_nsec);
	CHECK(&exp_list, peer.p_expiry.head);
	CHECK(0, pthread_mutex_trylock(&exp_mtx));
	CHECK(0, pthread_mutex_unlock(&exp_mtx));
	clock_error = 0;
	peer.p_hdr.info.config.pic_flags.exp = 0;
	CHECK(0, fd_p_expi_update(&peer));

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	CHECK(EACCES, fd_tcp_client(&socket, (sSA *)&address, sizeof(address), NULL, 0));
	CHECK(-1, socket);
	CHECK(1, failed_socket >= 0);
	CHECK(-1, fcntl(failed_socket, F_GETFD));
	error = errno;
	CHECK(EBADF, error);

	PASSTEST();
}

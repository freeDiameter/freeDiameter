#include "tests.h"
#include <fcntl.h>

static int clock_error;
static int failed_socket = -1;
static struct fd_peer *event_peer;
static int event_count;
static int transition_dropped;
static int transition_freed;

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

static int mock_event_timedget(struct fifo *queue, struct timespec *timeout, int timeoutcode,
			       int *code, size_t *size, void **data)
{
	static const unsigned char request[] = {
		1, 0, 0, 20, CMD_FLAG_REQUEST, 0, 1, 1,
		0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1
	};

	if (!event_peer)
		return fd_event_timedget(queue, timeout, timeoutcode, code, size, data);
	event_count++;
	if (event_count == 1) {
		struct fd_msg_pmdl *pmdl;
		event_peer->p_state = STATE_OPEN_NEW;
		*data = malloc(fd_msg_pmdl_sizewithoverhead(sizeof(request)));
		CHECK(1, *data != NULL);
		memcpy(*data, request, sizeof(request));
		pmdl = fd_msg_pmdl_get_inbuf(*data, sizeof(request));
		fd_list_init(&pmdl->sentinel, NULL);
		CHECK(0, pthread_mutex_init(&pmdl->lock, NULL));
		*size = sizeof(request);
		*code = FDEVP_CNX_MSG_RECV;
	} else {
		*data = NULL;
		*size = 0;
		*code = FDEVP_TERMINATE;
	}
	return 0;
}

static int mock_fifo_set_max(struct fifo *queue, int max)
{
	if (event_peer && max == FD_PEER_SEND_QUEUE_MAX)
		return EIO;
	return fd_fifo_set_max(queue, max);
}

static void mock_hook_call(enum fd_hook_type type, struct msg *msg, struct fd_peer *peer,
			   void *other, struct fd_msg_pmdl *pmdl)
{
	if (event_peer && type == HOOK_MESSAGE_DROPPED && other &&
	    !strcmp(other, "Peer state transition failed"))
		transition_dropped++;
	fd_hook_call(type, msg, peer, other, pmdl);
}

static int mock_msg_free(struct msg *msg)
{
	if (event_peer && transition_dropped)
		transition_freed++;
	return fd_msg_free(msg);
}

#define clock_gettime mock_clock_gettime
#define setsockopt mock_setsockopt
#define fd_event_timedget mock_event_timedget
#define fd_fifo_set_max mock_fifo_set_max
#define fd_hook_call mock_hook_call
#define fd_msg_free mock_msg_free
#include "../libfdcore/p_psm.c"
#include "../libfdcore/p_expiry.c"
#include "../libfdcore/peers.c"
#include "../libfdcore/tcp.c"
#undef fd_msg_free
#undef fd_hook_call
#undef fd_fifo_set_max
#undef fd_event_timedget
#undef setsockopt
#undef clock_gettime

struct peer_free_test {
	struct fd_peer *peer;
	pthread_mutex_t mutex;
	pthread_cond_t cond;
	int started;
	int finished;
	int result;
};

static void *peer_free_test_thread(void *arg)
{
	struct peer_free_test *test = arg;

	CHECK(0, pthread_mutex_lock(&test->mutex));
	test->started = 1;
	CHECK(0, pthread_cond_signal(&test->cond));
	CHECK(0, pthread_mutex_unlock(&test->mutex));

	test->result = fd_peer_free(&test->peer);

	CHECK(0, pthread_mutex_lock(&test->mutex));
	test->finished = 1;
	CHECK(0, pthread_cond_signal(&test->cond));
	CHECK(0, pthread_mutex_unlock(&test->mutex));
	return NULL;
}

static void test_peer_free_expiry_lock(void)
{
	struct peer_free_test test;
	struct timespec deadline;
	pthread_t thread;
	int wait_result = 0;

	memset(&test, 0, sizeof(test));
	CHECK(0, fd_peer_alloc(&test.peer));
	test.peer->p_hdr.info.config.pic_flags.exp = 1;
	test.peer->p_hdr.info.config.pic_lft = 60;
	CHECK(0, fd_p_expi_update(test.peer));
	CHECK(&exp_list, test.peer->p_expiry.head);
	CHECK(0, pthread_mutex_init(&test.mutex, NULL));
	CHECK(0, pthread_cond_init(&test.cond, NULL));

	CHECK(0, pthread_mutex_lock(&exp_mtx));
	CHECK(0, pthread_create(&thread, NULL, peer_free_test_thread, &test));
	CHECK(0, pthread_mutex_lock(&test.mutex));
	while (!test.started)
		CHECK(0, pthread_cond_wait(&test.cond, &test.mutex));
	CHECK(0, clock_gettime(CLOCK_REALTIME, &deadline));
	deadline.tv_sec++;
	while (!test.finished && wait_result == 0)
		wait_result = pthread_cond_timedwait(&test.cond, &test.mutex, &deadline);
	CHECK(ETIMEDOUT, wait_result);
	CHECK(0, pthread_mutex_unlock(&test.mutex));
	CHECK(0, pthread_mutex_unlock(&exp_mtx));

	CHECK(0, pthread_join(thread, NULL));
	CHECK(0, test.result);
	CHECK(1, test.peer == NULL);
	CHECK(1, FD_IS_LIST_EMPTY(&exp_list));
	CHECK(0, pthread_cond_destroy(&test.cond));
	CHECK(0, pthread_mutex_destroy(&test.mutex));
}

#define EXPIRY_RACE_PEERS 2000

struct expiry_race_test {
	struct fd_peer *peers[EXPIRY_RACE_PEERS];
	int inserted;
};

/* Frees each peer as soon as it is linked, like the garbage collector does with zombie peers. */
static void *expiry_race_free_thread(void *arg)
{
	struct expiry_race_test *test = arg;
	int i;

	for (i = 0; i < EXPIRY_RACE_PEERS; i++) {
		while (__atomic_load_n(&test->inserted, __ATOMIC_ACQUIRE) <= i)
			sched_yield();
		CHECK(0, fd_peer_free(&test->peers[i]));
	}
	return NULL;
}

/* Run the real expiry thread while expiry nodes are inserted and freed concurrently.
 * Peers are inserted with decreasing timeouts so each one becomes the list head and wakes the expiry
 * thread. Without synchronization in fd_peer_free, ThreadSanitizer reports the race from the issue
 * (and the expiry thread may crash on a torn or freed list head). */
static void test_expiry_free_race(void)
{
	static struct expiry_race_test test;
	pthread_t expiry, freer;
	int i;

	for (i = 0; i < EXPIRY_RACE_PEERS; i++) {
		CHECK(0, fd_peer_alloc(&test.peers[i]));
		test.peers[i]->p_hdr.info.config.pic_flags.exp = 1;
		test.peers[i]->p_hdr.info.config.pic_lft = 1000000 - i;
	}
	CHECK(0, pthread_create(&expiry, NULL, exp_th_fct, NULL));
	CHECK(0, pthread_create(&freer, NULL, expiry_race_free_thread, &test));
	for (i = 0; i < EXPIRY_RACE_PEERS; i++) {
		CHECK(0, fd_p_expi_update(test.peers[i]));
		__atomic_store_n(&test.inserted, i + 1, __ATOMIC_RELEASE);
	}
	CHECK(0, pthread_join(freer, NULL));
	CHECK(0, fd_thr_term(&expiry));
	CHECK(1, FD_IS_LIST_EMPTY(&exp_list));
}

static void test_failed_open_transition(void)
{
	struct fd_peer *peer = NULL;

	CHECK(0, fd_msg_init());
	CHECK(0, fd_peer_alloc(&peer));
	CHECK(0, fd_fifo_new(&peer->p_events, 0));
	peer->p_hdr.info.pi_diamid = strdup("transition.example");
	CHECK(1, peer->p_hdr.info.pi_diamid != NULL);
	peer->p_hdr.info.pi_diamidlen = strlen(peer->p_hdr.info.pi_diamid);
	CHECK(0, fd_psm_start());
	event_peer = peer;
	p_psm_th(peer);
	event_peer = NULL;
	CHECK(1, event_count);
	CHECK(1, transition_dropped);
	CHECK(1, transition_freed);
	CHECK(STATE_ZOMBIE, fd_peer_getstate(peer));
	CHECK(0, fd_peer_free(&peer));
}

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

	test_failed_open_transition();
	test_peer_free_expiry_lock();
	test_expiry_free_race();

	PASSTEST();
}

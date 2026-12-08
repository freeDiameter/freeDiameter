#include "tests.h"

static int move_calls, move_error, retry_count, clock_error;
static time_t monotonic_seconds;

static int mock_fifo_move(struct fifo *old, struct fifo *new, struct fifo **location)
{
	(void)old;
	(void)new;
	(void)location;
	move_calls++;
	return move_calls <= retry_count ? EAGAIN : move_error;
}

static int mock_clock_gettime(clockid_t clock, struct timespec *value)
{
	(void)clock;
	if (clock_error) {
		errno = clock_error;
		return -1;
	}
	value->tv_sec = monotonic_seconds;
	value->tv_nsec = 0;
	return 0;
}

static int mock_usleep(useconds_t delay)
{
	(void)delay;
	monotonic_seconds++;
	return 0;
}

#define fd_fifo_move mock_fifo_move
#define clock_gettime mock_clock_gettime
#define usleep mock_usleep
#include "../libfdcore/cnxctx.c"
#undef usleep
#undef clock_gettime
#undef fd_fifo_move

int main(int argc, char *argv[])
{
	struct cnxctx conn;

	INIT_FD();
	memset(&conn, 0, sizeof(conn));

	move_calls = 0;
	retry_count = 0;
	move_error = EINVAL;
	CHECK(EINVAL, cnx_move_late_events(&conn, NULL, NULL));
	CHECK(1, move_calls);

	move_calls = 0;
	retry_count = 2;
	move_error = 0;
	CHECK(0, cnx_move_late_events(&conn, NULL, NULL));
	CHECK(3, move_calls);

	move_calls = 0;
	retry_count = 1;
	move_error = EINVAL;
	CHECK(EINVAL, cnx_move_late_events(&conn, NULL, NULL));
	CHECK(2, move_calls);

	move_calls = 0;
	retry_count = 10;
	monotonic_seconds = 0;
	CHECK(ETIMEDOUT, cnx_move_late_events(&conn, NULL, NULL));
	CHECK(5, move_calls);
	CHECK(5, monotonic_seconds);

	move_calls = 0;
	clock_error = EIO;
	CHECK(EIO, cnx_move_late_events(&conn, NULL, NULL));
	CHECK(1, move_calls);

	PASSTEST();
}

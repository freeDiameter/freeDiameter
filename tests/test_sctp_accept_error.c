#include "tests.h"
#include "cnxctx.h"

#ifndef DISABLE_SCTP
static int status_error;
static int notice_count, error_count, peer_in_log, reason_in_log, delay_count;

static unsigned int mock_sleep(unsigned int seconds)
{
	delay_count += seconds;
	errno = EACCES;
	return 0;
}

static void capture_log(int level, const char *format, va_list args)
{
	char message[2048];

	vsnprintf(message, sizeof(message), format, args);
	if (level == FD_LOG_NOTICE)
		notice_count++;
	if (level >= FD_LOG_ERROR)
		error_count++;
	if (level >= FD_LOG_NOTICE) {
		if (strstr(message, "127.0.0.1"))
			peer_in_log++;
		if (strstr(message, strerror(status_error)))
			reason_in_log++;
	}
	if (level >= FD_LOG_NOTICE)
		fprintf(stderr, "%s\n", message);
}

static int mock_sctp_get_str_info(int sock, uint16_t *in, uint16_t *out, sSS *primary)
{
	(void)sock;
	(void)primary;
	errno = EACCES;
	if (status_error)
		return status_error;
	*in = *out = 1;
	return 0;
}

#define fd_sctp_get_str_info mock_sctp_get_str_info
#define sleep mock_sleep
#include "../libfdcore/cnxctx.c"
#undef sleep
#undef fd_sctp_get_str_info

static void check_accept(struct cnxctx *listener, struct sockaddr_in *address,
			 int status, int delayed)
{
	struct cnxctx *client;
	int sock, error, notices, errors, peers, reasons, delay;

	sock = socket(AF_INET, SOCK_STREAM, 0);
	CHECK(1, sock >= 0);
	CHECK(0, connect(sock, (sSA *)address, sizeof(*address)));
	status_error = status;
	notice_count = error_count = peer_in_log = reason_in_log = delay_count = 0;
	errno = 0;
	client = fd_cnx_serv_accept(listener);
	error = errno;
	notices = notice_count;
	errors = error_count;
	peers = peer_in_log;
	reasons = reason_in_log;
	delay = delay_count;
	if (status) {
		CHECK(1, client == NULL);
		CHECK(ECONNABORTED, error);
		CHECK(FD_SERVER_ACCEPT_RETRY, fd_server_accept_error_action(error));
		CHECK(!delayed, notices);
		CHECK(delayed, errors);
		CHECK(1, peers);
		CHECK(1, reasons);
		CHECK(delayed, delay);
	} else {
		CHECK(1, client != NULL);
		CHECK(0, notices);
		CHECK(0, errors);
		CHECK(0, delay);
		CHECK(1, client->cc_sctp_para.pairs);
		fd_cnx_destroy(client);
	}
	CHECK(0, close(sock));
}
#endif

int main(int argc, char *argv[])
{
	INIT_FD();
#ifndef DISABLE_SCTP
	{
		struct sockaddr_in address;
		socklen_t length = sizeof(address);
		struct cnxctx *listener = fd_cnx_init(0);

		CHECK(1, listener != NULL);
		listener->cc_socket = socket(AF_INET, SOCK_STREAM, 0);
		CHECK(1, listener->cc_socket > 0);
		listener->cc_family = AF_INET;
		listener->cc_proto = IPPROTO_SCTP;
		memset(&address, 0, sizeof(address));
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		CHECK(0, bind(listener->cc_socket, (sSA *)&address, sizeof(address)));
		CHECK(0, getsockname(listener->cc_socket, (sSA *)&address, &length));
		CHECK(0, listen(listener->cc_socket, 5));
		CHECK(0, fd_log_handler_register(capture_log));

		{
			uint16_t in, out;
			int sock = socket(AF_INET, SOCK_STREAM, 0);
			int ret;

			CHECK(1, sock > 0);
			CHECK(0, close(sock));
			error_count = 0;
			ret = fd_sctp_get_str_info(sock, &in, &out, NULL);
			CHECK(EBADF, ret);
			CHECK(0, error_count);
		}

		check_accept(listener, &address, EINVAL, 0);
		check_accept(listener, &address, ENOTCONN, 0);
		check_accept(listener, &address, ECONNABORTED, 0);
		check_accept(listener, &address, ECONNRESET, 0);
		check_accept(listener, &address, EINTR, 0);
		check_accept(listener, &address, ENOTSUP, 1);
		check_accept(listener, &address, EBADF, 1);
		check_accept(listener, &address, ENOMEM, 1);
		check_accept(listener, &address, EIO, 1);
		check_accept(listener, &address, 0, 0);
		CHECK(0, fd_log_handler_unregister());
		fd_cnx_destroy(listener);
	}
#endif
	PASSTEST();
}

#include <freeDiameter/extension.h>
#include "libdiameap.h"
#include "diameap_tls.h"
#include <dlfcn.h>

#define REQUIRE(condition) do { \
	if (!(condition)) { \
		LOG_E("EAP-TLS test failed at line %d: %s", __LINE__, #condition); \
		exit(1); \
	} \
} while (0)

struct buffer {
	unsigned char *data;
	size_t length;
};

struct transport {
	struct buffer input;
	struct buffer output;
};

static void append(struct buffer *buffer, const void *data, size_t length)
{
	unsigned char *next = realloc(buffer->data, buffer->length + length);
	REQUIRE(next || !length);
	buffer->data = next;
	if (length)
		memcpy(buffer->data + buffer->length, data, length);
	buffer->length += length;
}

static ssize_t pull(gnutls_transport_ptr_t pointer, void *data, size_t length)
{
	struct transport *transport = pointer;
	struct buffer *input = &transport->input;
	if (!input->length) {
		errno = EAGAIN;
		return -1;
	}
	if (length > input->length)
		length = input->length;
	memcpy(data, input->data, length);
	input->length -= length;
	memmove(input->data, input->data + length, input->length);
	return length;
}

static ssize_t push(gnutls_transport_ptr_t pointer, const void *data, size_t length)
{
	struct transport *transport = pointer;
	append(&transport->output, data, length);
	return length;
}

/* Isolate the actual EAP plugin from SQL, without bypassing certificate identity mapping. */
int diameap_get_eap_user(struct eap_user *user, char *name)
{
	if (strcmp(name, "client.localdomain"))
		return EACCES;
	user->id = 42;
	user->userid = (u8 *)strdup(name);
	user->useridLength = strlen(name);
	user->password = (u8 *)strdup("");
	user->proposed_eap_method = TYPE_EAP_TLS;
	user->proposed_eap_method_vendor = VENDOR_IETF;
	REQUIRE(user->userid && user->password);
	return 0;
}

int main(int argc, char **argv)
{
	void *plugin;
	int (*configure)(char *);
	int (*init)(struct eap_state_machine *);
	int (*build)(struct eap_state_machine *, u8, struct eap_packet *);
	int (*process)(struct eap_state_machine *, struct eap_packet *);
	boolean (*done)(struct eap_state_machine *);
	int (*keys)(struct eap_state_machine *, u8 **, int *, u8 **, int *);
	void (*release)(void *);
	void (*unregister)(void);
	struct eap_state_machine server = {0};
	struct transport transport = {0};
	gnutls_certificate_credentials_t credentials;
	gnutls_session_t client;
	int client_done = 0, protected_success = 0, fragments = 0, round;
	int expected_success, tls13;
	size_t output_offset = 0, flight_length = 0;
	struct buffer flight = {0};
	u8 *msk, *emsk;
	int msk_length, emsk_length;

	REQUIRE(argc == 9);
	expected_success = !strcmp(argv[8], "success");
	tls13 = !strcmp(argv[7], "TLS1.3");
	REQUIRE(!fd_core_initialize());
	plugin = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!plugin)
		LOG_E("dlopen: %s", dlerror());
	REQUIRE(plugin);
#define LOAD(symbol, pointer) do { \
	*(void **)(&(pointer)) = dlsym(plugin, symbol); \
	REQUIRE(pointer); \
} while (0)
	LOAD("eap_tls_configure", configure);
	LOAD("eap_tls_init", init);
	LOAD("eap_tls_buildReq", build);
	LOAD("eap_tls_process", process);
	LOAD("eap_tls_isDone", done);
	LOAD("eap_tls_getKey", keys);
	LOAD("eap_tls_free", release);
	LOAD("eap_tls_unregister", unregister);
	REQUIRE(!configure(argv[2]));
	{
		static const unsigned char invalid[][7] = {
			{0},
			{TLS_FLAG_LENGTH, 0},
			{TLS_FLAG_LENGTH | TLS_FLAG_MORE, 0, 1, 0, 1, 1},
			{TLS_FLAG_MORE, 1},
			{TLS_FLAG_LENGTH, 0, 0, 0, 1, 1, 2}
		};
		static const size_t lengths[] = {1, 2, 6, 2, 7};
		size_t i;
		for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
			struct eap_state_machine invalid_server = {0};
			struct eap_packet response = {0};
			REQUIRE(!init(&invalid_server));
			REQUIRE(!diameap_eap_new(EAP_RESPONSE, 1, TYPE_EAP_TLS,
				(u8 *)invalid[i], lengths[i], &response));
			REQUIRE(!process(&invalid_server, &response));
			REQUIRE(done(&invalid_server) && !invalid_server.user.success);
			release(invalid_server.methodData);
			free(response.data);
		}
	}
	server.user.userid = (u8 *)strdup(tls13 ? "@localdomain" : "client.localdomain");
	server.user.useridLength = strlen((char *)server.user.userid);
	REQUIRE(!init(&server));
	REQUIRE(keys(&server, &msk, &msk_length, &emsk, &emsk_length) == EACCES);
	REQUIRE(!msk && !emsk && !msk_length && !emsk_length);
	REQUIRE(!gnutls_certificate_allocate_credentials(&credentials));
	REQUIRE(gnutls_certificate_set_x509_trust_file(credentials, argv[3], GNUTLS_X509_FMT_PEM) > 0);
	REQUIRE(!gnutls_certificate_set_x509_key_file(credentials, argv[4], argv[5], GNUTLS_X509_FMT_PEM));
	REQUIRE(!gnutls_init(&client, GNUTLS_CLIENT | GNUTLS_NO_TICKETS));
	REQUIRE(!gnutls_priority_set_direct(client, argv[6], NULL));
	REQUIRE(!gnutls_credentials_set(client, GNUTLS_CRD_CERTIFICATE, credentials));
	gnutls_session_set_verify_cert(client, "server.localdomain", 0);
	gnutls_transport_set_ptr(client, &transport);
	gnutls_transport_set_pull_function(client, pull);
	gnutls_transport_set_push_function(client, push);

	for (round = 0; round < 256 && !done(&server); round++) {
		struct eap_packet request = {0}, response = {0};
		struct tls_msg packet = {0};
		unsigned char *encoded;
		int encoded_length, ret;
		unsigned char flags;
		size_t offset;

		REQUIRE(!build(&server, round & 255, &request));
		REQUIRE(request.length >= 6 && request.data[0] == EAP_REQUEST &&
			request.data[4] == TYPE_EAP_TLS);
		flags = request.data[5];
		offset = flags & TLS_FLAG_LENGTH ? 10 : 6;
		REQUIRE(request.length >= offset);
		if (flags & TLS_FLAG_MORE)
			fragments++;
		if (output_offset < transport.output.length) {
			REQUIRE(flags == 0 && request.length == 6);
		} else if (flags & TLS_FLAG_START) {
			REQUIRE(round == 0 && request.length == 6);
		} else {
			append(&flight, request.data + offset, request.length - offset);
			if (flags & TLS_FLAG_LENGTH)
				flight_length = G32BIGE(request.data + 6);
		}
		if (!(flags & TLS_FLAG_MORE) && output_offset == transport.output.length) {
			if (flight_length)
				REQUIRE(flight.length == flight_length);
			append(&transport.input, flight.data, flight.length);
			flight.length = flight_length = 0;
			free(transport.output.data);
			memset(&transport.output, 0, sizeof(transport.output));
			output_offset = 0;
			if (!client_done) {
				ret = gnutls_handshake(client);
				REQUIRE(ret == 0 || ret == GNUTLS_E_AGAIN || ret == GNUTLS_E_INTERRUPTED);
				client_done = ret == 0;
			}
			if (client_done && tls13) {
				unsigned char success;
				ret = gnutls_record_recv(client, &success, 1);
				if (ret == 1) {
					REQUIRE(success == 0 && !protected_success);
					protected_success = 1;
				} else {
					REQUIRE(ret == GNUTLS_E_AGAIN || ret == GNUTLS_E_INTERRUPTED);
				}
			}
		}
		if (output_offset < transport.output.length) {
			size_t remaining = transport.output.length - output_offset;
			packet.datalength = remaining > 512 ? 512 : remaining;
			packet.data = transport.output.data + output_offset;
			if (remaining > 512) {
				packet.flags = TLS_FLAG_MORE;
				fragments++;
				if (!output_offset) {
					packet.flags |= TLS_FLAG_LENGTH;
					packet.length = transport.output.length;
				}
			}
			output_offset += packet.datalength;
		}
		REQUIRE(!diameap_tls_new_tls_packet(&encoded, &encoded_length, packet));
		REQUIRE(!diameap_eap_new(EAP_RESPONSE, request.data[1], TYPE_EAP_TLS,
			encoded, encoded_length, &response));
		free(encoded);
		REQUIRE(!process(&server, &response));
		free(response.data);
		free(request.data);
	}
	REQUIRE(done(&server));
	REQUIRE(!!server.user.success == expected_success);
	if (expected_success) {
		unsigned char material[128], method_id[64];
		const char type = TYPE_EAP_TLS;
		char *description = gnutls_session_get_desc(client);
		REQUIRE(client_done && fragments > 0);
		REQUIRE(!strcmp(gnutls_protocol_get_name(gnutls_protocol_get_version(client)), argv[7]));
		REQUIRE(!tls13 || (protected_success && server.user.id == 42 &&
			!strcmp((char *)server.user.userid, "client.localdomain")));
		REQUIRE(!keys(&server, &msk, &msk_length, &emsk, &emsk_length));
		REQUIRE(msk_length == 64 && emsk_length == 64);
		if (tls13) {
			REQUIRE(!gnutls_prf_rfc5705(client, sizeof("EXPORTER_EAP_TLS_Key_Material") - 1,
				"EXPORTER_EAP_TLS_Key_Material", 1, &type, 128, (char *)material));
			REQUIRE(!gnutls_prf_rfc5705(client, sizeof("EXPORTER_EAP_TLS_Method-Id") - 1,
				"EXPORTER_EAP_TLS_Method-Id", 1, &type, 64, (char *)method_id));
			REQUIRE(server.key_name_length == 65 && server.key_name[0] == type &&
				!memcmp(server.key_name + 1, method_id, 64));
		} else {
			REQUIRE(!gnutls_prf(client, sizeof("client EAP encryption") - 1,
				"client EAP encryption", 0, 0, NULL, 128, (char *)material));
		}
		REQUIRE(!memcmp(msk, material, 64) && !memcmp(emsk, material + 64, 64));
		free(msk);
		free(emsk);
		LOG_N("EAP_TLS_PASS %s (%d fragments)", description, fragments);
		gnutls_free(description);
	} else {
		REQUIRE(!protected_success);
		REQUIRE(keys(&server, &msk, &msk_length, &emsk, &emsk_length) == EACCES);
		LOG_N("EAP_TLS_PASS rejected certificate");
	}
	release(server.methodData);
	free(server.user.userid);
	free(server.user.password);
	gnutls_deinit(client);
	gnutls_certificate_free_credentials(credentials);
	free(transport.input.data);
	free(transport.output.data);
	free(flight.data);
	unregister();
	REQUIRE(!dlclose(plugin));
	fd_core_shutdown();
	fd_core_wait_shutdown_complete();
	return 0;
}

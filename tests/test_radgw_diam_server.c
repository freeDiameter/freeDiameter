/*
 * Software License Agreement (BSD License)
 * Copyright (c) 2026, WIDE Project and NICT
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the WIDE Project or NICT nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <freeDiameter/extension.h>
#include <string.h>

static struct dict_object *aa_request;
static struct dict_object *accounting_request;
static struct dict_object *user_name;
static struct dict_object *destination_realm;
static struct dict_object *nas_ip_address;
static struct dict_object *auth_request_type;
static struct dict_object *auth_application_id;
static struct dict_object *auth_session_state;
static struct dict_object *session_timeout;
static struct dict_object *session_id;
static struct dict_object *accounting_record_type;
static struct dict_object *accounting_record_number;
static struct dict_object *acct_application_id;
static struct disp_hdl *aa_handler_hdl;
static struct disp_hdl *acct_handler_hdl;

static int add_u32(struct msg *msg, struct dict_object *model, uint32_t number)
{
	struct avp *avp = NULL;
	union avp_value value;

	memset(&value, 0, sizeof(value));
	value.u32 = number;
	CHECK_FCT(fd_msg_avp_new(model, 0, &avp));
	CHECK_FCT(fd_msg_avp_setvalue(avp, &value));
	CHECK_FCT(fd_msg_avp_add(msg, MSG_BRW_LAST_CHILD, avp));
	return 0;
}

static int avp_matches(struct msg *msg, struct dict_object *model,
		       const unsigned char *expected, size_t expected_len)
{
	struct avp *avp = NULL;
	struct avp_hdr *header = NULL;
	int ret;

	ret = fd_msg_search_avp(msg, model, &avp);
	if (ret) {
		LOG_E("RADIUS gateway test could not search an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	if (!avp)
		return 0;
	ret = fd_msg_avp_hdr(avp, &header);
	if (ret) {
		LOG_E("RADIUS gateway test could not read an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	return header->avp_value->os.len == expected_len &&
		!memcmp(header->avp_value->os.data, expected, expected_len);
}

static int avp_u32_matches(struct msg *msg, struct dict_object *model,
			   uint32_t expected)
{
	struct avp *avp = NULL;
	struct avp_hdr *header = NULL;
	int ret;

	ret = fd_msg_search_avp(msg, model, &avp);
	if (ret) {
		LOG_E("RADIUS gateway test could not search an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	if (!avp)
		return 0;
	ret = fd_msg_avp_hdr(avp, &header);
	if (ret) {
		LOG_E("RADIUS gateway test could not read an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	return header->avp_value->u32 == expected;
}

static int avp_u32_value(struct msg *msg, struct dict_object *model,
			 uint32_t *value)
{
	struct avp *avp = NULL;
	struct avp_hdr *header = NULL;
	int ret;

	ret = fd_msg_search_avp(msg, model, &avp);
	if (ret) {
		LOG_E("RADIUS gateway test could not search an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	if (!avp)
		return 0;
	ret = fd_msg_avp_hdr(avp, &header);
	if (ret) {
		LOG_E("RADIUS gateway test could not read an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	*value = header->avp_value->u32;
	return 1;
}

static int avp_os_value(struct msg *msg, struct dict_object *model,
			const unsigned char **value, size_t *length)
{
	struct avp *avp = NULL;
	struct avp_hdr *header = NULL;
	int ret;

	ret = fd_msg_search_avp(msg, model, &avp);
	if (ret) {
		LOG_E("RADIUS gateway test could not search an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	if (!avp)
		return 0;
	ret = fd_msg_avp_hdr(avp, &header);
	if (ret) {
		LOG_E("RADIUS gateway test could not read an expected AVP: %s",
			strerror(ret));
		return 0;
	}
	*value = header->avp_value->os.data;
	*length = header->avp_value->os.len;
	return 1;
}

static int handle_aa_request(struct msg **msg, struct avp *avp,
			     struct session *session, void *data,
			     enum disp_action *action)
{
	static const unsigned char expected_user[] = "alice@localdomain";
	static const unsigned char expected_realm[] = "localdomain";
	static const unsigned char expected_nas_ip[] = {127, 0, 0, 1};
	int user_ok, realm_ok, nas_ip_ok, request_type_ok;
	int valid;

	(void)avp;
	(void)session;
	(void)data;
	(void)action;

	CHECK_PARAMS(msg && *msg);

	user_ok = avp_matches(*msg, user_name, expected_user, sizeof(expected_user) - 1);
	realm_ok = avp_matches(*msg, destination_realm, expected_realm,
		sizeof(expected_realm) - 1);
	nas_ip_ok = avp_matches(*msg, nas_ip_address, expected_nas_ip,
		sizeof(expected_nas_ip));
	request_type_ok = avp_u32_matches(*msg, auth_request_type, 3);
	valid = user_ok && realm_ok && nas_ip_ok && request_type_ok;

	if (valid)
		LOG_N("RADGW_TEST_AA_REQUEST_OK");
	else
		LOG_E("RADGW_TEST_AA_REQUEST_INVALID: user=%d realm=%d nas-ip=%d request-type=%d",
			user_ok, realm_ok, nas_ip_ok, request_type_ok);

	CHECK_FCT(fd_msg_new_answer_from_req(fd_g_config->cnf_dict, msg, 0));
	CHECK_FCT(add_u32(*msg, auth_request_type, 3));
	CHECK_FCT(add_u32(*msg, auth_application_id, 1));
	CHECK_FCT(add_u32(*msg, auth_session_state, 1));
	CHECK_FCT(fd_msg_rescode_set(*msg,
		valid ? "DIAMETER_SUCCESS" : "DIAMETER_UNABLE_TO_COMPLY",
		NULL, NULL, 1));
	if (valid)
		CHECK_FCT(add_u32(*msg, session_timeout, 120));
	return fd_msg_send(msg, NULL, NULL);
}

static int handle_accounting_request(struct msg **msg, struct avp *avp,
				     struct session *session, void *data,
				     enum disp_action *action)
{
	static const unsigned char expected_user[] = "alice@localdomain";
	static const unsigned char expected_realm[] = "localdomain";
	const unsigned char *sid = NULL;
	size_t sid_len = 0;
	uint32_t record_number = 0;
	int session_id_ok, record_type_ok, record_number_ok, app_id_ok;
	int valid;

	(void)avp;
	(void)session;
	(void)data;
	(void)action;

	CHECK_PARAMS(msg && *msg);

	session_id_ok = avp_os_value(*msg, session_id, &sid, &sid_len) && sid_len > 0;
	record_type_ok = avp_u32_matches(*msg, accounting_record_type, 2);
	record_number_ok = avp_u32_value(*msg, accounting_record_number, &record_number);
	app_id_ok = avp_u32_matches(*msg, acct_application_id, 3);
	valid = session_id_ok && record_type_ok && record_number_ok && app_id_ok &&
		avp_matches(*msg, user_name, expected_user, sizeof(expected_user) - 1) &&
		avp_matches(*msg, destination_realm, expected_realm, sizeof(expected_realm) - 1);

	if (valid)
		LOG_N("RADGW_TEST_ACR_REQUEST_OK:%.*s", (int)sid_len, sid);
	else
		LOG_E("RADGW_TEST_ACR_REQUEST_INVALID: session-id=%d record-type=%d record-number=%d app-id=%d",
			session_id_ok, record_type_ok, record_number_ok, app_id_ok);

	CHECK_FCT(fd_msg_new_answer_from_req(fd_g_config->cnf_dict, msg, 0));
	CHECK_FCT(add_u32(*msg, accounting_record_type, 2));
	CHECK_FCT(add_u32(*msg, accounting_record_number, record_number));
	CHECK_FCT(add_u32(*msg, acct_application_id, 3));
	CHECK_FCT(fd_msg_rescode_set(*msg,
		valid ? "DIAMETER_SUCCESS" : "DIAMETER_UNABLE_TO_COMPLY",
		NULL, NULL, 1));
	return fd_msg_send(msg, NULL, NULL);
}

static int test_radgw_diam_server_init(char *config)
{
	struct disp_when when;
	struct disp_when acct_when;

	(void)config;
	memset(&when, 0, sizeof(when));
	memset(&acct_when, 0, sizeof(acct_when));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_APPLICATION,
		APPLICATION_BY_NAME, "Diameter Network Access Server Application",
		&when.app, ENOENT));
	CHECK_FCT(fd_disp_app_support(when.app, NULL, 1, 0));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_COMMAND, CMD_BY_NAME,
		"AA-Request", &aa_request, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"User-Name", &user_name, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Destination-Realm", &destination_realm, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"NAS-IP-Address", &nas_ip_address, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Auth-Request-Type", &auth_request_type, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Auth-Application-Id", &auth_application_id, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Auth-Session-State", &auth_session_state, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Session-Timeout", &session_timeout, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_APPLICATION,
		APPLICATION_BY_NAME, "Diameter Base Accounting", &acct_when.app, ENOENT));
	CHECK_FCT(fd_disp_app_support(acct_when.app, NULL, 0, 1));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_COMMAND, CMD_BY_NAME,
		"Accounting-Request", &accounting_request, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Session-Id", &session_id, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Accounting-Record-Type", &accounting_record_type, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Accounting-Record-Number", &accounting_record_number, ENOENT));
	CHECK_FCT(fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME,
		"Acct-Application-Id", &acct_application_id, ENOENT));

	when.command = aa_request;
	CHECK_FCT(fd_disp_register(handle_aa_request, DISP_HOW_CC, &when,
		NULL, &aa_handler_hdl));
	acct_when.command = accounting_request;
	CHECK_FCT(fd_disp_register(handle_accounting_request, DISP_HOW_CC,
		&acct_when, NULL, &acct_handler_hdl));
	return 0;
}

void fd_ext_fini(void)
{
	int ret;

	if (aa_handler_hdl) {
		ret = fd_disp_unregister(&aa_handler_hdl, NULL);
		if (ret)
			LOG_E("RADIUS gateway test could not unregister its AA-Request handler: %s",
				strerror(ret));
	}
	if (acct_handler_hdl) {
		ret = fd_disp_unregister(&acct_handler_hdl, NULL);
		if (ret)
			LOG_E("RADIUS gateway test could not unregister its accounting handler: %s",
				strerror(ret));
	}
}

EXTENSION_ENTRY("test_radgw_diam_server", test_radgw_diam_server_init,
	"dict_nasreq");

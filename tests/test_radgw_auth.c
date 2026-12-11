/*********************************************************************************************************
* Software License Agreement (BSD License)                                                               *
* Copyright (c) 2026, WIDE Project and NICT                                                               *
* All rights reserved.                                                                                   *
*                                                                                                        *
* Redistribution and use in source and binary forms, with or without modification, are permitted provided *
* that the following conditions are met:                                                                 *
*                                                                                                        *
* * Redistributions of source code must retain the above copyright notice, this list of conditions and   *
*   the following disclaimer.                                                                            *
* * Redistributions in binary form must reproduce the above copyright notice, this list of conditions   *
*   and the following disclaimer in the documentation and/or other materials provided with the          *
*   distribution.                                                                                       *
* * Neither the name of the WIDE Project or NICT nor the names of its contributors may be used to        *
*   endorse or promote products derived from this software without specific prior written permission.    *
*                                                                                                        *
* THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED *
* WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A *
* PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR *
* ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT   *
* LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS     *
* INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR *
* TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF   *
* ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.                                                             *
*********************************************************************************************************/

#include "tests.h"
#include "../extensions/app_radgw/rgw_common.h"

static int fail_reply;
static struct radius_attr_hdr *test_add_attr(struct radius_msg *msg, u8 type, const u8 *data, size_t len)
{
	if (fail_reply && type == RADIUS_ATTR_REPLY_MESSAGE) {
		errno = ENOMEM;
		return NULL;
	}
	return radius_msg_add_attr(msg, type, data, len);
}

#define radius_msg_add_attr test_add_attr
#include "../extensions/app_radgw/rgwx_auth.c"
#undef radius_msg_add_attr

int rgw_clients_getkey(struct rgw_client *cli, unsigned char **key, size_t *key_len)
{
	return EINVAL;
}

int rgw_clients_get_origin(struct rgw_client *cli, DiamId_t *fqdn, size_t *fqdnlen, DiamId_t *realm, size_t *realmlen)
{
	return EINVAL;
}

static struct dict_object *avp_model(const char *name)
{
	struct dict_object *model = NULL;
	CHECK( 0, fd_dict_search(fd_g_config->cnf_dict, DICT_AVP, AVP_BY_NAME, name, &model, ENOENT) );
	return model;
}

static struct avp *add_avp(msg_or_avp *parent, struct dict_object *model, union avp_value *value)
{
	struct avp *avp = NULL;
	CHECK( 0, fd_msg_avp_new(model, 0, &avp) );
	if (value)
		CHECK( 0, fd_msg_avp_setvalue(avp, value) );
	CHECK( 0, fd_msg_avp_add(parent, MSG_BRW_LAST_CHILD, avp) );
	return avp;
}

static void check_answer(struct rgwp_config *cs, const unsigned char *host, size_t host_len,
			 struct dict_object *failed_model, const char *expected, size_t expected_len, int fail)
{
	struct msg *msg = NULL;
	struct avp *failed;
	struct radius_msg *rad;
	union avp_value value;
	size_t i, offset = 0, count = 0;

	/* The Reply-Message text is built in a 253-byte buffer and truncated if longer. */
	if (expected_len > 253)
		expected_len = 253;
	CHECK( 0, fd_msg_new(NULL, 0, &msg) );
	CHECK( 0, fd_msg_new_session(msg, (os0_t)"radius-test", strlen("radius-test")) );
	value.os.data = (unsigned char *)"origin.example";
	value.os.len = strlen((char *)value.os.data);
	add_avp(msg, cs->dict.Origin_Host, &value);
	add_avp(msg, cs->dict.Origin_Realm, &value);
	value.u32 = ER_DIAMETER_UNABLE_TO_COMPLY;
	add_avp(msg, cs->dict.Result_Code, &value);
	if (host) {
		value.os.data = (unsigned char *)host;
		value.os.len = host_len;
		add_avp(msg, cs->dict.Error_Reporting_Host, &value);
	}
	if (failed_model) {
		failed = add_avp(msg, cs->dict.Failed_AVP, NULL);
		add_avp(failed, failed_model, NULL);
	}
	rad = radius_msg_new(RADIUS_CODE_ACCESS_REJECT, 0);
	CHECK( 1, rad != NULL );
	fail_reply = fail;
	CHECK( fail ? ENOMEM : 0, auth_diam_ans(cs, &msg, &rad, NULL) );
	fail_reply = 0;
	if (!fail) {
		for (i = 0; i < rad->attr_used; i++) {
			struct radius_attr_hdr *attr = (struct radius_attr_hdr *)(rad->buf + rad->attr_pos[i]);
			size_t len = attr->length - sizeof(*attr);
			if (attr->type != RADIUS_ATTR_REPLY_MESSAGE)
				continue;
			CHECK( 1, len <= 253 && offset + len <= expected_len );
			CHECK( 0, memcmp(attr + 1, expected + offset, len) );
			offset += len;
			count++;
		}
		CHECK( expected_len, offset );
		CHECK( (expected_len + 252) / 253, count );
	}
	CHECK( 0, fd_msg_free(msg) );
	radius_msg_free(rad);
	free(rad);
}

int main(int argc, char *argv[])
{
	struct rgwp_config cs;
	struct dict_object *long_model;
	char host[601], expected[700], name[301];
	size_t i;
	struct dict_avp_data data = { 900001, 0, name, 0, 0, AVP_TYPE_OCTETSTRING };
	const size_t lengths[] = { 0, 1, 231, 232, 233, 600 };

	INIT_FD();
	CHECK( 0, fd_msg_init() );
	memset(&cs, 0, sizeof(cs));
	CHECK( 0, fd_sess_handler_create(&cs.sess_hdl, (void *)free, NULL, NULL) );
	cs.dict.Origin_Host = avp_model("Origin-Host");
	cs.dict.Origin_Realm = avp_model("Origin-Realm");
	cs.dict.Result_Code = avp_model("Result-Code");
	cs.dict.Error_Message = avp_model("Error-Message");
	cs.dict.Error_Reporting_Host = avp_model("Error-Reporting-Host");
	cs.dict.Failed_AVP = avp_model("Failed-AVP");
	cs.dict.Session_Timeout = avp_model("Session-Timeout");
	cs.dict.Authorization_Lifetime = avp_model("Authorization-Lifetime");
	cs.dict.Re_Auth_Request_Type = avp_model("Re-Auth-Request-Type");

	memset(host, 'h', sizeof(host));
	for (i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++) {
		memcpy(expected, "Error-Reporting-Host: ", 22);
		memcpy(expected + 22, host, lengths[i]);
		check_answer(&cs, (unsigned char *)host, lengths[i], NULL, expected, 22 + lengths[i], 0);
	}
	host[3] = '\0';
	memcpy(expected, "Error-Reporting-Host: hhh", 25);
	check_answer(&cs, (unsigned char *)host, 20, NULL, expected, 25, 0);
	check_answer(&cs, (unsigned char *)host, 20, NULL, expected, 25, 1);

	memset(name, 'n', sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';
	CHECK( 0, fd_dict_new(fd_g_config->cnf_dict, DICT_AVP, &data, NULL, &long_model) );
	memcpy(expected, "Failed-AVP: ", 12);
	memcpy(expected + 12, name, strlen(name));
	check_answer(&cs, NULL, 0, long_model, expected, 12 + strlen(name), 0);
	check_answer(&cs, NULL, 0, long_model, expected, 12 + strlen(name), 1);

	CHECK( 0, fd_sess_handler_destroy(&cs.sess_hdl, NULL) );
	PASSTEST();
}

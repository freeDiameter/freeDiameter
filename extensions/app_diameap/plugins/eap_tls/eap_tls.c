/*****************************************************************************************************
 * Software License Agreement (BSD License)
 * Author : Souheil Ben Ayed <souheil@tera.ics.keio.ac.jp>
 *
 * Copyright (c) 2009-2010, Souheil Ben Ayed, Teraoka Laboratory of Keio University, and the WIDE Project
 * All rights reserved.
 *
 * Redistribution and use of this software in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgement:
 *    This product includes software developed by Souheil Ben Ayed <souheil@tera.ics.keio.ac.jp>.
 *
 * 4. Neither the name of Souheil Ben Ayed, Teraoka Laboratory of Keio University or the WIDE Project nor the
 *    names of its contributors may be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS ''AS IS'' AND ANY
 * EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY
 * DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *****************************************************************************************************/


#include "eap_tls.h"

struct tls_config    tls_global_conf;

__attribute__((visibility("default")))
int eap_tls_configure(char * configfile);

__attribute__((visibility("default")))
int eap_tls_init(struct eap_state_machine *smd);

__attribute__((visibility("default")))
int eap_tls_initPickUp(struct eap_state_machine *smd);

__attribute__((visibility("default")))
int eap_tls_buildReq(struct eap_state_machine *smd, u8 eap_md5,
		struct eap_packet * eapPacket);

__attribute__((visibility("default")))
int eap_tls_getTimeout(struct eap_state_machine *smd, int * timeout);

__attribute__((visibility("default")))
boolean eap_tls_check(struct eap_state_machine *smd,
		struct eap_packet *eapRespData);

__attribute__((visibility("default")))
int eap_tls_process(struct eap_state_machine *smd,
		struct eap_packet *eapRespData);

__attribute__((visibility("default")))
boolean eap_tls_isDone(struct eap_state_machine *smd);

__attribute__((visibility("default")))
int eap_tls_getKey(struct eap_state_machine *smd, u8** msk, int * msklen, u8** emsk, int * emsklen);

__attribute__((visibility("default")))
void eap_tls_unregister(void);

__attribute__((visibility("default")))
void eap_tls_free(void * data);

REGISTER_METHOD("eap_tls", "eap_tls_configure", "eap_tls_init", "eap_tls_initPickUp", "eap_tls_buildReq", "eap_tls_getTimeout", "eap_tls_check", "eap_tls_process", "eap_tls_isDone", "eap_tls_getKey", "eap_tls_unregister", "eap_tls_free")
;

int eap_tls_configure(char * configfile)
{
	int ret;
	extern FILE * eaptlsin;

	if (configfile)
	{
		tls_global_conf.conffile = configfile;
	}
	tls_global_conf.certfile = NULL;
	tls_global_conf.keyfile = NULL;
	tls_global_conf.cafile = NULL;
	tls_global_conf.crlfile = NULL;
	tls_global_conf.priority = NULL;
	tls_global_conf.check_cert_cn_username = FALSE;

	/*Parse EAP TLS configuration file */
	eaptlsin = fopen(tls_global_conf.conffile, "r");
	if (!eaptlsin)
	{
		int serr = errno;
		TRACE_DEBUG(INFO,"%s[EAP-TLS] Unable to open configuration file %s for reading: %s",DIAMEAP_EXTENSION, tls_global_conf.conffile, strerror(errno));
		return serr;
	}

	/* call yacc parser */
	ret = eaptlsparse(&tls_global_conf);
	fclose(eaptlsin);
	CHECK_FCT(eaptlslex_destroy());
	CHECK_FCT(ret);


	tls_global_conf.max_size = 1024;

	/* Initializing GnuTLS library */
	ret = diameap_tls_init(&tls_global_conf);

	return ret;
}

int eap_tls_init(struct eap_state_machine *smd)
{
	int ret;
	struct tls_data *data = NULL;
	CHECK_MALLOC(data = malloc(sizeof(struct tls_data)));
	memset(data, 0, sizeof(struct tls_data));
	CHECK_FCT(diameap_tls_initialize(data));
	ret = diameap_tls_init_session(&tls_global_conf, data);

	if (ret) {
		if (data->session)
			gnutls_deinit(data->session);
		free(data);
		return ret;
	}
	smd->methodData = data;
	return 0;
}

int eap_tls_initPickUp(struct eap_state_machine *smd)
{
	return 0;
}

int eap_tls_buildReq(struct eap_state_machine *smd, u8 id,
		struct eap_packet * eapPacket)
{
	struct tls_data * data;
	data = (struct tls_data *) smd->methodData;

	if (data->more_toreceive == TRUE)
	{
		CHECK_FCT(diameap_eap_tls_buildReq_ack(id,eapPacket));
		return 0;
	}

	if (data->state == START)
	{
		CHECK_FCT(diameap_eap_tls_buildReq_start(id,eapPacket));
		return 0;
	}

	if (data->state == CONTINUE)
	{
		diameap_eap_tls_buildReq_data(data, id, eapPacket);

		smd->methodData = (struct tls_data*) data;
		return 0;
	}

	return 0;
}

int eap_tls_getTimeout(struct eap_state_machine *smd, int * timeout)
{
	return 0;
}

boolean eap_tls_check(struct eap_state_machine *smd,
		struct eap_packet *eapRespData)
{
	eap_type type;
	if(diameap_eap_get_type(eapRespData,&type)!=0){
		goto cf;
	}
	if (type == TYPE_EAP_TLS)
	{
		return TRUE;
	}
cf:
	TRACE_DEBUG(INFO,"%s[EAP-TLS] EAP-TLS check failed: Received EAP packet with different EAP-Type (Type = %d)",DIAMEAP_EXTENSION, type);
	return FALSE;
}

static int eap_tls_authenticate(struct eap_state_machine *smd, struct tls_data *data)
{
	const gnutls_datum_t *list;
	unsigned int count;
	gnutls_x509_crt_t cert;
	char *name = NULL;
	size_t length = 0;
	int ret;
	boolean tls13 = gnutls_protocol_get_version(data->session) == GNUTLS_TLS1_3;

	if (!tls13 && !tls_global_conf.check_cert_cn_username)
		return 0;
	list = gnutls_certificate_get_peers(data->session, &count);
	if (!list || !count)
		return EACCES;
	CHECK_GNUTLS_DO(gnutls_x509_crt_init(&cert), return EINVAL);
	ret = gnutls_x509_crt_import(cert, &list[0], GNUTLS_X509_FMT_DER);
	if (ret >= 0)
		ret = gnutls_x509_crt_get_dn_by_oid(cert, GNUTLS_OID_X520_COMMON_NAME,
						 0, 0, NULL, &length);
	if (ret == GNUTLS_E_SHORT_MEMORY_BUFFER) {
		name = malloc(length);
		if (name)
			ret = gnutls_x509_crt_get_dn_by_oid(cert, GNUTLS_OID_X520_COMMON_NAME,
							 0, 0, name, &length);
		else
			ret = GNUTLS_E_MEMORY_ERROR;
	}
	gnutls_x509_crt_deinit(cert);
	if (ret < 0 || !name || !length || strlen(name) != length) {
		LOG_E("EAP-TLS requires a nonempty certificate CN without embedded NULs.");
		free(name);
		return EACCES;
	}
	if (tls13) {
		struct eap_user user = {0};
		/* The outer identity selects the method, never the authorized account. */
		ret = diameap_get_eap_user(&user, name);
		if (!ret && (user.proposed_eap_method != TYPE_EAP_TLS ||
			     user.proposed_eap_method_vendor != VENDOR_IETF))
			ret = EACCES;
		if (!ret) {
			free(smd->user.userid);
			free(smd->user.password);
			smd->user.id = user.id;
			smd->user.userid = user.userid;
			smd->user.useridLength = user.useridLength;
			smd->user.password = user.password;
			smd->user.passwordLength = user.passwordLength;
		} else {
			free(user.userid);
			free(user.password);
		}
	} else {
		ret = length == smd->user.useridLength &&
		      !memcmp(name, smd->user.userid, length) ? 0 : EACCES;
	}
	free(name);
	if (ret)
		LOG_E("EAP-TLS certificate identity is not authorized.");
	return ret;
}

int eap_tls_process(struct eap_state_machine *smd,
		struct eap_packet *eapRespData)
{
	struct tls_data * data;
	data = (struct tls_data *) smd->methodData;
	struct tls_msg tlsmsg = {0};
	if (diameap_eap_tls_parse(&tlsmsg,eapRespData))
		goto failed;

	if ((tlsmsg.datalength == 0))
	{
		if (tlsmsg.flags || data->more_toreceive)
			goto failed;
		if (data->more_tosend_length > 0)
		{
			//ACK and more to send
			return 0;
		}
		else
		{
			//Success
			if (data->authenticated && data->success_sent && !data->more_toreceive)
			{
				data->state = SUCCESS;
				smd->user.success = TRUE;
				return 0;
			}
			goto failed;
		}

	}

	if (data->authenticated || data->more_tosend_length)
		goto failed;
	if (data->more_toreceive == TRUE)
	{
		//reassemble received fragment to TLS Response
		if ((tlsmsg.flags & TLS_FLAG_LENGTH) ||
		    diameap_tls_reassemble(&data->tlsResp,tlsmsg))
			goto failed;
	}
	else
	{
		//receive the first fragment or a complete TLS message
		if (((tlsmsg.flags & TLS_FLAG_MORE) && !(tlsmsg.flags & TLS_FLAG_LENGTH)) ||
		    ((tlsmsg.flags & TLS_FLAG_LENGTH) && tlsmsg.length < tlsmsg.datalength) ||
		    diameap_tls_copy(&data->tlsResp,tlsmsg))
			goto failed;
	}

	if (tlsmsg.flags & TLS_FLAG_MORE)
	{
		data->more_toreceive = TRUE;
		free(tlsmsg.data);
		smd->methodData = (struct tls_data*) data;
		return 0;
	}
	else
	{
		//last fragment received
		data->more_toreceive = FALSE;
	}
	data->state = CONTINUE;
	if ((data->tlsResp.flags & TLS_FLAG_LENGTH) &&
	    data->tlsResp.length != data->tlsResp.datalength)
		goto failed;
	free(tlsmsg.data);
	tlsmsg.data = NULL;
	diameap_tls_process_receive(data);
	if (data->state == FAILURE)
		goto failed;
	if (data->handshake) {
		if (eap_tls_authenticate(smd, data))
			goto failed;
		data->authenticated = TRUE;
		if (gnutls_protocol_get_version(data->session) == GNUTLS_TLS1_3) {
			const char success = 0;
			int ret = gnutls_record_send(data->session, &success, 1);
			if (ret != 1) {
				LOG_E("EAP-TLS protected success failed: %s", gnutls_strerror(ret));
				goto failed;
			}
		}
		data->success_pending = TRUE;
	}
	smd->methodData = (struct tls_data*) data;
	return 0;

failed:
	free(tlsmsg.data);
	LOG_E("EAP-TLS authentication failed.");
	data->state = FAILURE;
	smd->user.success = FALSE;
	return 0;
}

boolean eap_tls_isDone(struct eap_state_machine *smd)
{
	struct tls_data * data;
	data = (struct tls_data *) smd->methodData;
	if (data->state == CONTINUE || data->state == START)
	{
		return FALSE;
	}
	return TRUE;
}

int eap_tls_getKey(struct eap_state_machine *smd, u8 ** msk, int *msklen, u8 ** emsk, int *emsklen)
{
	struct tls_data * data;
	unsigned char material[128];
	const char type = TYPE_EAP_TLS;
	int ret;
	data = (struct tls_data *) smd->methodData;
	*msk = NULL;
	*msklen = 0;
	smd->key_name_length = 0;
	if (emsk) {
		*emsk = NULL;
		*emsklen = 0;
	}
	if (data->state != SUCCESS || !smd->user.success) {
		LOG_E("EAP-TLS keys requested before authenticated success.");
		return EACCES;
	}
	if (gnutls_protocol_get_version(data->session) == GNUTLS_TLS1_3) {
		ret = gnutls_prf_rfc5705(data->session,
			sizeof("EXPORTER_EAP_TLS_Key_Material") - 1,
			"EXPORTER_EAP_TLS_Key_Material", 1, &type,
			sizeof(material), (char *)material);
		if (ret >= 0)
			ret = gnutls_prf_rfc5705(data->session,
				sizeof("EXPORTER_EAP_TLS_Method-Id") - 1,
				"EXPORTER_EAP_TLS_Method-Id", 1, &type, 64,
				(char *)smd->key_name + 1);
	} else {
		gnutls_datum_t client, server;
		ret = gnutls_prf(data->session, sizeof("client EAP encryption") - 1,
			"client EAP encryption", 0, 0, NULL, sizeof(material), (char *)material);
		gnutls_session_get_random(data->session, &client, &server);
		if (ret >= 0 && client.size == 32 && server.size == 32) {
			memcpy(smd->key_name + 1, client.data, 32);
			memcpy(smd->key_name + 33, server.data, 32);
		} else if (ret >= 0) {
			ret = GNUTLS_E_INTERNAL_ERROR;
		}
	}
	if (ret < 0) {
		gnutls_memset(material, 0, sizeof(material));
		LOG_E("EAP-TLS key derivation failed: %s", gnutls_strerror(ret));
		return EINVAL;
	}
	CHECK_MALLOC_DO(*msk = malloc(64), {
		gnutls_memset(material, 0, sizeof(material));
		return ENOMEM;
	});
	if (emsk) {
		CHECK_MALLOC_DO(*emsk = malloc(64), {
			free(*msk);
			*msk = NULL;
			gnutls_memset(material, 0, sizeof(material));
			return ENOMEM;
		});
		memcpy(*emsk, material + 64, 64);
		*emsklen = 64;
	}
	memcpy(*msk, material, 64);
	gnutls_memset(material, 0, sizeof(material));
	*msklen = 64;
	smd->key_name[0] = type;
	smd->key_name_length = sizeof(smd->key_name);
	return 0;
}

void eap_tls_unregister(void)
{
	unsigned int i;
	if (tls_global_conf.cert_cred)
		gnutls_certificate_free_credentials(tls_global_conf.cert_cred);
	for (i = 0; i < tls_global_conf.crl_count; i++)
		gnutls_x509_crl_deinit(tls_global_conf.crls[i]);
	gnutls_free(tls_global_conf.crls);
	free(tls_global_conf.certfile);
	free(tls_global_conf.keyfile);
	free(tls_global_conf.cafile);
	free(tls_global_conf.crlfile);
	free(tls_global_conf.priority);
	gnutls_global_deinit();
}

void eap_tls_free(void * mdata)
{
	struct tls_data *data;
	data = (struct tls_data*) mdata;
	gnutls_deinit(data->session);
	if(data->tlsReq.data){
		free(data->tlsReq.data);
		data->tlsReq.data=NULL;
	}
	if(data->tlsResp.data){
		free(data->tlsResp.data);
		data->tlsResp.data=NULL;
	}
	free(data);
	data=NULL;
}

//send TLS ACK Request (empty TLS msg)
int diameap_eap_tls_buildReq_ack(u8 id, struct eap_packet * eapPacket)
{
	u8* payload;
	struct tls_msg tlsmsg;
	int len;
	CHECK_FCT(diameap_tls_new(&tlsmsg));
	CHECK_FCT(diameap_tls_new_tls_packet(&payload,&len,tlsmsg));
	CHECK_FCT(diameap_eap_new(EAP_REQUEST,id,TYPE_EAP_TLS,payload,len,eapPacket));
	free(payload);
	return 0;
}

// parse EAP TLS msg
int diameap_eap_tls_parse(struct tls_msg * tlsmsg, struct eap_packet *eapPacket)
{
	u8 *datatls;
	int len, ret;

	//initialize a new empty EAP TLS msg
	diameap_tls_new(tlsmsg);
	//retrieve the data field from EAP Packet
	CHECK_FCT(diameap_eap_get_data(eapPacket, &datatls, &len));
	//parse EAP TLS msg
	ret = diameap_tls_parse(datatls, len, tlsmsg);
	free(datatls);
	CHECK_FCT(ret);
	return 0;
}

int diameap_eap_tls_buildReq_start(u8 id, struct eap_packet * eapPacket)
{
	u8* payload;
	struct tls_msg tlsmsg;
	int len;
	CHECK_FCT(diameap_tls_new(&tlsmsg));
	CHECK_FCT(diameap_tls_set_flags(&tlsmsg,TLS_FLAG_START));
	CHECK_FCT(diameap_tls_new_tls_packet(&payload,&len,tlsmsg));
	CHECK_FCT(diameap_eap_new(EAP_REQUEST,id,TYPE_EAP_TLS,payload,len,eapPacket));
	free(payload);
	return 0;
}

int diameap_eap_tls_buildReq_data(struct tls_data * data, int id,
		struct eap_packet * eapPacket)
{
	struct tls_msg tlsmsg;
	u8* datatosend;
	u8 * eaptls_data;
	int length = 0;

	diameap_tls_new(&tlsmsg);

	if (data->more_tosend_length == 0)
	{
		//First fragment of message or the only fragment of message
		data->more_tosend_length = data->tlsReq.datalength;
	}
	if (data->more_tosend_length > tls_global_conf.max_size)
	{
		//New fragment of message. Is not the last fragment.
		length = tls_global_conf.max_size;
		CHECK_FCT(diameap_tls_set_flags(&tlsmsg,TLS_FLAG_MORE));
		if (data->more_tosend_length == data->tlsReq.datalength)
		{
			//The first fragment of message
			CHECK_FCT(diameap_tls_set_message_length(&tlsmsg,data->tlsReq.datalength));//set L flag and length value
		}
	}
	else
	{
		//The last fragment or the only fragment.
		length = data->more_tosend_length;
	}

	datatosend = malloc(sizeof(u8) * length);
	U8COPY(datatosend,0,length,data->tlsReq.data+(data->tlsReq.datalength-data->more_tosend_length));
	data->more_tosend_length -= length;
	CHECK_FCT(diameap_tls_set_data(&tlsmsg,datatosend,length));

	CHECK_FCT(diameap_tls_new_tls_packet(&eaptls_data,&length,tlsmsg));
	CHECK_FCT(diameap_eap_new(EAP_REQUEST,id,TYPE_EAP_TLS,eaptls_data,length,eapPacket));
	free(datatosend);
	free(tlsmsg.data);
	free(eaptls_data);

	if (data->more_tosend_length == 0)
	{
		free(data->tlsReq.data);
		diameap_tls_new(&data->tlsReq);
		if (data->success_pending)
			data->success_sent = TRUE;
	}
	return 0;
}

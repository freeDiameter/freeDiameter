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


#include "diameap_tls.h"
#include "libdiameap.h"

//GCRY_THREAD_OPTION_PTHREAD_IMPL;

static int diameap_tls_priority_init(gnutls_priority_t *cache, const char *priority)
{
	const char *base = priority ? priority : "NORMAL:-VERS-ALL:+VERS-TLS1.3:+VERS-TLS1.2:+VERS-DTLS1.2";
	const char *error = NULL;
	const unsigned int *versions;
	int ret, count, i;

	ret = gnutls_priority_init(cache, base, &error);
	if (ret < 0) {
		LOG_E("Invalid TLS priorities '%s' at '%s': %s", base,
		      error ? error : "", gnutls_strerror(ret));
		return ret;
	}
	count = gnutls_priority_protocol_list(*cache, &versions);
	for (i = 0; i < count; i++) {
		switch (versions[i]) {
		case GNUTLS_SSL3:
		case GNUTLS_TLS1_0:
		case GNUTLS_TLS1_1:
		case GNUTLS_DTLS0_9:
		case GNUTLS_DTLS1_0:
			LOG_N("WARNING: TLS_Prio enables deprecated %s (older than TLS/DTLS 1.2); use only for legacy interoperability.",
			      gnutls_protocol_get_name(versions[i]));
			break;
		}
	}
	return ret;
}

static int diameap_tls_check_revocation(gnutls_session_t session, struct tls_config *config)
{
	const gnutls_datum_t *chain;
	unsigned int count, i, j;
	time_t now = time(NULL);

	chain = gnutls_certificate_get_peers(session, &count);
	if (!chain || !count || !config->crl_count || now == (time_t)-1)
		return GNUTLS_E_CERTIFICATE_ERROR;
	for (i = 0; i < count; i++) {
		gnutls_x509_crt_t cert, issuer = NULL;
		int ret, covered = 0;
		CHECK_GNUTLS_DO(gnutls_x509_crt_init(&cert), return GNUTLS_E_CERTIFICATE_ERROR);
		ret = gnutls_x509_crt_import(cert, &chain[i], GNUTLS_X509_FMT_DER);
		if (ret >= 0 && gnutls_x509_crt_check_issuer(cert, cert)) {
			gnutls_x509_crt_deinit(cert);
			continue;
		}
		if (ret >= 0) {
			ret = gnutls_certificate_get_issuer(config->cert_cred, cert, &issuer,
							  GNUTLS_TL_GET_COPY);
			if (ret < 0 && i + 1 < count) {
				ret = gnutls_x509_crt_init(&issuer);
				if (ret >= 0)
					ret = gnutls_x509_crt_import(issuer, &chain[i + 1], GNUTLS_X509_FMT_DER);
			}
		}
		for (j = 0; ret >= 0 && j < config->crl_count; j++) {
			unsigned int status = 0;
			gnutls_x509_crl_t crl = config->crls[j];
			time_t issued = gnutls_x509_crl_get_this_update(crl);
			time_t expires = gnutls_x509_crl_get_next_update(crl);
			if (!gnutls_x509_crl_check_issuer(crl, issuer) ||
			    issued == (time_t)-1 || expires == (time_t)-1 ||
			    issued > now || expires <= now)
				continue;
			if (gnutls_x509_crl_verify(crl, &issuer, 1, 0, &status) < 0 || status)
				continue;
			if (gnutls_x509_crt_check_revocation(cert, &crl, 1) != 0) {
				ret = GNUTLS_E_CERTIFICATE_ERROR;
				break;
			}
			covered = 1;
		}
		if (issuer)
			gnutls_x509_crt_deinit(issuer);
		gnutls_x509_crt_deinit(cert);
		if (ret < 0 || !covered)
			return GNUTLS_E_CERTIFICATE_ERROR;
	}
	return 0;
}

static int diameap_tls_verify(gnutls_session_t session)
{
	struct tls_config *config = gnutls_session_get_ptr(session);
	unsigned int status = 0;
	gnutls_typed_vdata_st purpose = {
		.type = GNUTLS_DT_KEY_PURPOSE_OID,
		.data = (unsigned char *)GNUTLS_KP_TLS_WWW_CLIENT,
		.size = 0
	};
	int ret;

	ret = gnutls_certificate_verify_peers(session, &purpose, 1, &status);
	if (ret < 0 || status) {
		LOG_E("EAP-TLS client certificate verification failed: %s, status 0x%x",
		      gnutls_strerror(ret), status);
		return GNUTLS_E_CERTIFICATE_ERROR;
	}
	if (gnutls_protocol_get_version(session) == GNUTLS_TLS1_3 &&
	    diameap_tls_check_revocation(session, config) < 0) {
		LOG_E("EAP-TLS 1.3 requires valid, current issuer CRLs for the client chain (RFC 9190).");
		return GNUTLS_E_CERTIFICATE_ERROR;
	}
	return 0;
}

int diameap_tls_init(struct tls_config * tls_conf)
{
	CHECK_GNUTLS_DO( gnutls_global_init(), return EINVAL );

	gnutls_global_set_log_function(diameap_tls_log);
	//gnutls_global_set_log_level(9);


	if(tls_conf->cafile ==NULL){
		fd_log_error("%s[EAP-TLS] Missing certification authority (CA) certificates. Please provide CA configuration directive.", DIAMEAP_EXTENSION);
		return EINVAL;
	}
	if( !tls_conf->certfile || !tls_conf->keyfile){
		fd_log_error("%s[EAP-TLS] Missing private Key. Please provide Cred configuration directive.", DIAMEAP_EXTENSION);
		return EINVAL;
	}

	CHECK_GNUTLS_DO( gnutls_certificate_allocate_credentials(&tls_conf->cert_cred), return EINVAL );

	CHECK_GNUTLS_DO( gnutls_certificate_set_x509_trust_file(tls_conf->cert_cred,
			tls_conf->cafile, GNUTLS_X509_FMT_PEM), return EINVAL );

	if (tls_conf->crlfile)
	{
		gnutls_datum_t crls;
		CHECK_GNUTLS_DO( gnutls_certificate_set_x509_crl_file(tls_conf->cert_cred,
				tls_conf->crlfile, GNUTLS_X509_FMT_PEM), return EINVAL );
		CHECK_GNUTLS_DO(gnutls_load_file(tls_conf->crlfile, &crls), return EINVAL);
		int ret = gnutls_x509_crl_list_import2(&tls_conf->crls, &tls_conf->crl_count,
						     &crls, GNUTLS_X509_FMT_PEM, 0);
		gnutls_free(crls.data);
		CHECK_GNUTLS_DO(ret, return EINVAL);
	}

	CHECK_GNUTLS_DO( gnutls_certificate_set_x509_key_file(tls_conf->cert_cred,
			tls_conf->certfile, tls_conf->keyfile, GNUTLS_X509_FMT_PEM), return EINVAL );

	gnutls_certificate_set_verify_function(tls_conf->cert_cred, diameap_tls_verify);
	return 0;
}

void diameap_tls_log(int lev, const char * text)
{
	u8 * msg;
	if (text == NULL)
		return;
	msg = (u8 *) strdup(text);
	int i;
	for (i = 0; (G8(text+i) != '\n') && (G8(text+i) != '\0'); i++)
	{
	}
	P8((msg+i),'\0');
	fd_log_debug("%s[EAP-TLS] GNUTLS log[%d] : %s", DIAMEAP_EXTENSION, lev, msg);
	free(msg);
}

int diameap_tls_init_session(struct tls_config * tls_conf,
		struct tls_data * data)
{
	gnutls_priority_t cache;
	const unsigned int *versions;
	int count, i, ret;

	CHECK_GNUTLS_DO(diameap_tls_priority_init(&cache, tls_conf->priority), return EINVAL);
	count = gnutls_priority_protocol_list(cache, &versions);
	for (i = 0; i < count; i++) {
		if (versions[i] != GNUTLS_TLS1_0 && versions[i] != GNUTLS_TLS1_1 &&
		    versions[i] != GNUTLS_TLS1_2 && versions[i] != GNUTLS_TLS1_3 &&
		    versions[i] != GNUTLS_DTLS1_2) {
			LOG_E("EAP-TLS only supports TLS 1.0 through 1.3.");
			gnutls_priority_deinit(cache);
			return EINVAL;
		}
	}
	ret = gnutls_init(&data->session, GNUTLS_SERVER | GNUTLS_NO_TICKETS);
	if (ret >= 0)
		ret = gnutls_priority_set(data->session, cache);
	gnutls_priority_deinit(cache);
	CHECK_GNUTLS_DO(ret, return EINVAL);
	gnutls_session_set_ptr(data->session, tls_conf);

	CHECK_GNUTLS_DO( gnutls_credentials_set(data->session, GNUTLS_CRD_CERTIFICATE,
			tls_conf->cert_cred), return EINVAL);

	/* request client certificate if any.
	 */
	gnutls_certificate_server_set_request(data->session, GNUTLS_CERT_REQUIRE); //GNUTLS_CERT_REQUEST);

	gnutls_transport_set_pull_function(data->session, diameap_tls_receive);
	gnutls_transport_set_push_function(data->session, diameap_tls_send);
	gnutls_transport_set_ptr(data->session, (gnutls_transport_ptr_t) data);

	/* starting version 2.12, this call is not needed */
	//gnutls_transport_set_lowat(data->session, 0);
	
	return 0;
}

ssize_t diameap_tls_receive(gnutls_transport_ptr_t ptr, void *buffer,
		size_t length)
{
	struct tls_data * data = (struct tls_data *) ptr;
	if (data->p_length == 0)
	{
		errno = EWOULDBLOCK;
		return -1;
	}
	if (length > data->p_length)
	{
		length = data->p_length;
	}
	memcpy(buffer, data->tlsResp.data + (data->tlsResp.datalength
			- data->p_length), length);
	data->p_length -= length;

	return length;
}

ssize_t diameap_tls_send(gnutls_transport_ptr_t ptr, const void *buffer,
		size_t length)
{
	struct tls_data * data = (struct tls_data *) ptr;
	u8 *next;
	if (length > 65536 - data->tlsReq.datalength) {
		LOG_E("EAP-TLS output exceeds the 64 KiB flight limit.");
		errno = EMSGSIZE;
		return -1;
	}
	next = realloc(data->tlsReq.data, data->tlsReq.datalength + length);
	if (!next) {
		LOG_E("Allocating EAP-TLS output failed.");
		errno = ENOMEM;
		return -1;
	}
	data->tlsReq.data = next;
	U8COPY(data->tlsReq.data,data->tlsReq.datalength,length,(u8*)buffer);
	data->tlsReq.datalength += length;

	return length;
}

int diameap_tls_new(struct tls_msg * tlsmsg)
{
	if (!tlsmsg)
	{
		return EINVAL;
	}
	tlsmsg->flags = 0x00;
	tlsmsg->length = 0;
	tlsmsg->data = NULL;
	tlsmsg->datalength = 0;
	return 0;
}

int diameap_tls_get_flags(struct tls_msg tlsmsg, u8 * flags)
{
	*flags = tlsmsg.flags;
	return 0;
}

int diameap_tls_set_flags(struct tls_msg * tlsmsg, u8 flags)
{
	if (!tlsmsg)
	{
		return EINVAL;
	}
	if ((flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
	{
		flags = flags ^ TLS_FLAG_LENGTH;
	}
	tlsmsg->flags = tlsmsg->flags | flags;
	return 0;
}

int diameap_tls_get_message_length(struct tls_msg tlsmsg, u32 * length)
{
	if ((tlsmsg.flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
	{
		*length = tlsmsg.length;
	}
	else
	{
		*length = 0;
	}
	return 0;
}

int diameap_tls_set_message_length(struct tls_msg * tlsmsg, u32 length)
{
	if (!tlsmsg)
	{
		return EINVAL;
	}
	if (length > 0)
	{
		tlsmsg->length = length;
		tlsmsg->flags = tlsmsg->flags | TLS_FLAG_LENGTH;
	}
	else
	{
		tlsmsg->length = 0;
		if ((tlsmsg->flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
		{
			tlsmsg->flags = tlsmsg->flags ^ TLS_FLAG_LENGTH;
		}
	}
	return 0;
}

int diameap_tls_get_data(struct tls_msg tlsmsg, u8** tls_data,
		u32 * data_length)
{
	if (tlsmsg.datalength > 0)
	{
		*tls_data = malloc(sizeof(u8) * tlsmsg.datalength);
		U8COPY(*tls_data,0,tlsmsg.datalength,tlsmsg.data);
		*data_length = tlsmsg.datalength;
	}
	else
	{
		*tls_data = NULL;
		*data_length = 0;
	}
	return 0;
}

int diameap_tls_set_data(struct tls_msg * tlsmsg, u8* tls_data, int data_length)
{
	if (!tlsmsg)
	{
		return EINVAL;
	}
	tlsmsg->data = malloc(sizeof(u8) * data_length);
	U8COPY(tlsmsg->data,0,data_length,tls_data);
	tlsmsg->datalength = data_length;
	return 0;
}

/*
 * data : returned data
 * eaptls_data : the TLS_Data field
 * length : the length of eaptls_data
 * flags : combination of flags et set
 */
int diameap_tls_new_tls_packet(u8** data, int * len, struct tls_msg tlsmsg)
{
	int buflen, pos = 0;

	buflen = 1;

	if ((tlsmsg.flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
	{
		buflen += 4;
	}

	if (tlsmsg.datalength > 0)
	{
		buflen += tlsmsg.datalength;
	}
	*data = malloc(sizeof(u8) * buflen);
	memset(*data, 0, sizeof(u8) * buflen);
	P8(*data,tlsmsg.flags);
	pos++;

	if ((tlsmsg.flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
	{
		P32BIGE(*data+pos,tlsmsg.length);
		pos += 4;
	}
	if (tlsmsg.data)
	{
		U8COPY(*data,pos,tlsmsg.datalength,tlsmsg.data);
	}
	*len = buflen;
	return 0;
}

int diameap_set_tls(struct tls_msg * tlsmsg, u8 flags, u32 length,
		u8 *tls_data, int data_length)
{
	diameap_tls_new(tlsmsg);
	diameap_tls_set_flags(tlsmsg, flags);
	diameap_tls_set_message_length(tlsmsg, length);
	diameap_tls_set_data(tlsmsg, tls_data, data_length);
	return 0;
}

int diameap_tls_parse(u8* data, int len, struct tls_msg * tlsmsg)
{

	if (data == NULL || len < 1)
		return EINVAL;
	int pos = 0;
	diameap_tls_new(tlsmsg);
	tlsmsg->flags = G8(data);
	if (tlsmsg->flags & ~(TLS_FLAG_LENGTH | TLS_FLAG_MORE)) {
		LOG_E("Invalid EAP-TLS response flags.");
		return EINVAL;
	}
	pos++;
	if ((tlsmsg->flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
	{
		if (len < 5)
			return EINVAL;
		tlsmsg->length = G32BIGE(data+1);
		if (!tlsmsg->length || tlsmsg->length > 65536) {
			LOG_E("Invalid EAP-TLS flight length.");
			return EINVAL;
		}
		pos = pos + 4;
	}

	if (len > pos)
	{
		CHECK_MALLOC(tlsmsg->data = malloc(len - pos));
		U8COPY(tlsmsg->data,0,(len-pos),data+pos);
		tlsmsg->datalength = len - pos;
	}
	else
	{
		tlsmsg->data = NULL;
		tlsmsg->datalength = 0;
	}
	return 0;
}

void diameap_tls_dump(struct tls_msg tlsmsg)
{
	u8 * data = NULL;
	u32 len;
	diameap_tls_get_data(tlsmsg, &data, &len);

	char * buf = NULL;
	size_t buflen = 0, bufoff = 0;

	CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "-------------Dump EAP-TLS msg-------------\n"), );

	u8 flags;
	diameap_tls_get_flags(tlsmsg, &flags);
	CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "\t -flags       		: %02x ", flags), );
	if (flags & TLS_FLAG_LENGTH)
		CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, " TLS_FLAG_LENGTH "), );
	if (flags & TLS_FLAG_MORE)
		CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, " TLS_FLAG_MORE "), );
	if (flags & TLS_FLAG_START)
		CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, " TLS_FLAG_START "), );
	CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "\n"), );
	if ((tlsmsg.flags & TLS_FLAG_LENGTH) == TLS_FLAG_LENGTH)
	{
		u32 length;
		diameap_tls_get_message_length(tlsmsg, &length);
		CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "\t -TLS msg length	: %u (0x%02x%02x%02x%02x)\n",
				length, (length >> 24) & 0xffU, (length >> 16) & 0xffU, (length
						>> 8) & 0xffU, length & 0xffU), );
	}
	CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "\t -data length		: %d \n", len), );
	/*
	if (len > 0)
	{
		int i;
		CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "\t -Data			: "), );
		for (i = 0; i < len; i++)
		{
			CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "%02x ", G8(data + i)), );
		}
		CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "\n"), );
	}
	*/
	CHECK_MALLOC_DO( fd_dump_extend( &buf, &buflen, &bufoff, "-------------End Dump EAP-TLS msg-------------\n"), );

	fd_log_debug("%s", buf ?: "Error dumping EAP-TLS msg");
	
	free(data);
	free(buf);
}

int diameap_tls_initialize(struct tls_data * data)
{
	if (!data)
	{
		return EINVAL;
	}
	data->state = START;
	data->more_tosend_length = 0;
	data->more_toreceive = FALSE;
	data->handshake = FALSE;
	data->authenticated = FALSE;
	data->success_pending = FALSE;
	data->success_sent = FALSE;
	return 0;
}

int diameap_tls_reassemble(struct tls_msg * to, struct tls_msg from)
{
	u8 *next;
	if (to->datalength > to->length || from.datalength > to->length - to->datalength) {
		LOG_E("EAP-TLS fragment exceeds the declared flight length.");
		return EINVAL;
	}
	CHECK_MALLOC(next = realloc(to->data, to->datalength + from.datalength));
	to->data = next;
	memcpy(to->data + to->datalength, from.data, from.datalength);
	to->datalength += from.datalength;
	return 0;
}

int diameap_tls_copy(struct tls_msg * to, struct tls_msg from)
{
	free(to->data);
	*to = from;
	to->data = NULL;
	if (from.datalength) {
		CHECK_MALLOC(to->data = malloc(from.datalength));
		memcpy(to->data, from.data, from.datalength);
	}
	return 0;
}

int diameap_tls_process_receive(struct tls_data * data)
{
	int ret;

	data->p_length = data->tlsResp.datalength;

	ret = gnutls_handshake(data->session);

	if (ret < 0 && ret != GNUTLS_E_AGAIN && ret != GNUTLS_E_INTERRUPTED) {
		LOG_E("EAP-TLS handshake failed: %s", gnutls_strerror(ret));
		data->state = FAILURE;
	}
	if (ret == GNUTLS_E_SUCCESS)
	{
		if (data->p_length != 0) {
			LOG_E("Unexpected trailing data after the EAP-TLS handshake.");
			data->state = FAILURE;
			return 0;
		}
		data->handshake = TRUE;
	}
	return 0;
}


/*********************************************************************************************************
* Software License Agreement (BSD License)                                                               *
* Author: Sebastien Decugis <sdecugis@freediameter.net>							 *
*													 *
* Copyright (c) 2026, WIDE Project and NICT								 *
* All rights reserved.											 *
* 													 *
* Redistribution and use of this software in source and binary forms, with or without modification, are  *
* permitted provided that the following conditions are met:						 *
* 													 *
* * Redistributions of source code must retain the above 						 *
*   copyright notice, this list of conditions and the 							 *
*   following disclaimer.										 *
*    													 *
* * Redistributions in binary form must reproduce the above 						 *
*   copyright notice, this list of conditions and the 							 *
*   following disclaimer in the documentation and/or other						 *
*   materials provided with the distribution.								 *
* 													 *
* * Neither the name of the WIDE Project or NICT nor the 						 *
*   names of its contributors may be used to endorse or 						 *
*   promote products derived from this software without 						 *
*   specific prior written permission of WIDE Project and 						 *
*   NICT.												 *
* 													 *
* THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED *
* WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A *
* PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR *
* ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT 	 *
* LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS 	 *
* INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR *
* TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF   *
* ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.								 *
*********************************************************************************************************/

#include "fdcore-internal.h"
#include <freeDiameter/discovery.h>

/* This file contains code to handle Disconnect Peer messages (DPR and DPA) */

/* Delay to use before next reconnect attempt */
int fd_p_dp_newdelay(struct fd_peer * peer) 
{
	int delay = peer->p_hdr.info.config.pic_tctimer ?: fd_g_config->cnf_timer_tc;
	
	switch (peer->p_hdr.info.runtime.pir_lastDC) {
		case ACV_DC_REBOOTING:
		default:
			/* We use TcTimer to attempt reconnection */
			break;
		case ACV_DC_BUSY:
			/* No need to hammer the overloaded peer */
			delay *= 10;
			break;
		case ACV_DC_NOT_FRIEND:
			/* He does not want to speak to us... let's retry a *lot* later maybe */
			delay *= 200;
			break;
	}
	return delay;
}

/* Handle a received message */
static int start_grace_deadline(struct fd_peer *peer)
{
	if (!peer->p_grace_deadline.tv_sec) {
		CHECK_SYS(clock_gettime(CLOCK_MONOTONIC, &peer->p_grace_deadline));
		peer->p_grace_deadline.tv_sec += DPR_TIMEOUT;
	}
	return 0;
}

int fd_p_dp_handle(struct msg ** msg, int req, struct fd_peer * peer)
{
	long to_receive, to_send;
	TRACE_ENTRY("%p %d %p", msg, req, peer);
	
	if (req) {
		/* We received a DPR, save the Disconnect-Cause and go to CLOSING_GRACE or terminate the connection */
		struct avp * dc;
		
		CHECK_FCT( fd_msg_search_avp ( *msg, fd_dict_avp_DC, &dc ));
		if (dc) {
			struct avp_hdr * hdr;
			CHECK_FCT(  fd_msg_avp_hdr( dc, &hdr )  );
			if (hdr->avp_value == NULL) {
				/* This is a sanity check */
				LOG_F("BUG: Unset value in Disconnect-Cause in DPR");
				ASSERT(0); /* To check if this really happens, and understand why... */
			}

			/* save the cause */
			peer->p_hdr.info.runtime.pir_lastDC = hdr->avp_value->u32;
			/* Only an authenticated, authorized OPEN peer may suppress
			 * future discovery attempts with a DPR cause. */
			if (peer->p_discovery && peer->p_discovery_open_reported) {
				if (hdr->avp_value->u32 == ACV_DC_BUSY)
					fd_peer_discovery_notify(peer, FD_DISCOVERY_PEER_BUSY);
				else if (hdr->avp_value->u32 == ACV_DC_NOT_FRIEND)
					fd_peer_discovery_notify(peer, FD_DISCOVERY_PEER_NOT_FRIEND);
				else
					fd_peer_discovery_notify(peer, ECONNRESET);
			}
		}
		if (TRACE_BOOL(INFO)) {
			if (dc) {
				struct dict_object * dictobj;
				struct dict_enumval_request er;
				memset(&er, 0, sizeof(er));
				
				/* prepare the request */
				CHECK_FCT( fd_dict_search( fd_g_config->cnf_dict, DICT_TYPE, TYPE_OF_AVP, fd_dict_avp_DC, &er.type_obj, ENOENT )  );
				er.search.enum_value.u32 = peer->p_hdr.info.runtime.pir_lastDC;
				
				/* Search the enum value */
				CHECK_FCT( fd_dict_search( fd_g_config->cnf_dict, DICT_ENUMVAL, ENUMVAL_BY_STRUCT, &er, &dictobj, 0 )  );
				if (dictobj) {
					CHECK_FCT( fd_dict_getval( dictobj, &er.search ) );
					TRACE_DEBUG(INFO, "Peer '%s' sent a DPR with cause: %s", peer->p_hdr.info.pi_diamid, er.search.enum_name);
				} else {
					TRACE_DEBUG(INFO, "Peer '%s' sent a DPR with unknown cause: %u", peer->p_hdr.info.pi_diamid, peer->p_hdr.info.runtime.pir_lastDC);
				}
			} else {
				TRACE_DEBUG(INFO, "Peer '%s' sent a DPR without Disconnect-Cause AVP", peer->p_hdr.info.pi_diamid);
			}
		}
		
		/* Now reply with a DPA */
		CHECK_FCT( fd_msg_new_answer_from_req ( fd_g_config->cnf_dict, msg, 0 ) );
		CHECK_FCT( fd_msg_rescode_set( *msg, "DIAMETER_SUCCESS", NULL, NULL, 1 ) );
		
		/* A request on another SCTP stream may still be in flight. */
		CHECK_FCT(start_grace_deadline(peer));
		CHECK_FCT( fd_psm_change_state(peer, STATE_CLOSING_GRACE) );
		CHECK_FCT( fd_psm_next_timeout(peer, 0, GRACE_TIMEOUT) );
		CHECK_FCT( fd_out_send( msg, NULL, peer, 0) );
	} else {
		/* We received a DPA */
		int curstate = fd_peer_getstate(peer);
		if (curstate != STATE_CLOSING_GRACE) {
			TRACE_DEBUG(INFO, "Ignoring DPA received in state %s", STATE_STR(curstate));
			CHECK_FCT(fd_msg_free(*msg));
			*msg = NULL;
			return 0;
		}
			
		/* In theory, we should control the Result-Code AVP. But since we will not go back to OPEN state here anyway, let's skip it */
		
		/* TODO("Control Result-Code in the DPA") */
		CHECK_FCT_DO( fd_msg_free( *msg ), /* continue */ );
		*msg = NULL;
		
		/* Do we still have pending exchanges with this peer? */
		CHECK_FCT( fd_peer_get_load_pending(&peer->p_hdr, &to_receive, &to_send) );
		if ((to_receive != 0) || (to_send != 0)) {
			TRACE_DEBUG(INFO, "Received DPA but pending load: [%ld, %ld], giving grace delay before closing", to_receive, to_send);
		}
		CHECK_FCT( fd_psm_next_timeout(peer, 0, GRACE_TIMEOUT) );
		peer->p_flags.pf_localterm = 1;
	}
	
	return 0;
}

/* Start disconnection of a peer: send DPR */
int fd_p_dp_initiate(struct fd_peer * peer, char * reason)
{
	struct msg * msg = NULL;
	struct dict_object * dictobj = NULL;
	struct avp * avp = NULL;
	struct dict_enumval_request er;
	union avp_value val;
	int ret;
	
	TRACE_ENTRY("%p %p", peer, reason);
	
	/* Create a new DWR instance */
	CHECK_FCT( fd_msg_new ( fd_dict_cmd_DPR, MSGFL_ALLOC_ETEID, &msg ) );
	
	/* Add the Origin information */
	CHECK_FCT_DO( fd_msg_add_origin ( msg, 0 ), { ret = __ret__; goto cleanup; } );
	
	/* Add the Disconnect-Cause */
	CHECK_FCT_DO( fd_msg_avp_new ( fd_dict_avp_DC, 0, &avp ), { ret = __ret__; goto cleanup; } );
	
	/* Search the value in the dictionary */
	memset(&er, 0, sizeof(er));
	CHECK_FCT_DO( fd_dict_search( fd_g_config->cnf_dict, DICT_TYPE, TYPE_OF_AVP, fd_dict_avp_DC, &er.type_obj, ENOENT ), { ret = __ret__; goto cleanup; } );
	er.search.enum_name = reason ?: "REBOOTING";
	CHECK_FCT_DO( fd_dict_search( fd_g_config->cnf_dict, DICT_ENUMVAL, ENUMVAL_BY_STRUCT, &er, &dictobj, ENOENT ), { ret = __ret__; goto cleanup; } );
	CHECK_FCT_DO( fd_dict_getval( dictobj, &er.search ), { ret = __ret__; goto cleanup; } );
	
	/* Set the value in the AVP */
	val.u32 = er.search.enum_value.u32;
	CHECK_FCT_DO( fd_msg_avp_setvalue( avp, &val ), { ret = __ret__; goto cleanup; } );
	CHECK_FCT_DO( fd_msg_avp_add( msg, MSG_BRW_LAST_CHILD, avp ), { ret = __ret__; goto cleanup; } );
	avp = NULL;
	
	/* Save the value also in the peer */
	peer->p_hdr.info.runtime.pir_lastDC = val.u32;
	
	/* Update the peer state and timer */
	CHECK_FCT_DO( start_grace_deadline(peer), { ret = __ret__; goto cleanup; } );
	peer->p_flags.pf_localterm = 1;
	CHECK_FCT_DO( fd_psm_change_state(peer, STATE_CLOSING_GRACE), { ret = __ret__; goto cleanup; } );
	CHECK_FCT_DO( fd_psm_next_timeout(peer, 0, DPR_TIMEOUT), { ret = __ret__; goto cleanup; } );
	
	/* Now send the DPR message */
	CHECK_FCT_DO( fd_out_send(&msg, NULL, peer, 0), /* ignore since we are on timeout anyway */ );
	
	ret = 0;
cleanup:
	if (avp)
		CHECK_FCT_DO( fd_msg_free(avp), );
	if (msg)
		CHECK_FCT_DO( fd_msg_free(msg), );
	return ret;
}

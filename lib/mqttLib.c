/*
    mqttLib.c -- MQTT Client Library Source

    This file is a catenation of all the source code. Amalgamating into a
    single file makes embedding simpler and the resulting application faster,
    by using compiler optimization within the library.

    Prepared by: buildLib.sh
 */

#include "mqtt.h"

#if ME_COM_MQTT


/********* Start of file src/mqttLib.c ************/

/*
    mqttLib.c - MQTT library

    Copyright (c) All Rights Reserved. See copyright notice at the bottom of the file.

    Spec: https://docs.oasis-open.org/mqtt/mqtt/v3.1.1/os/mqtt-v3.1.1-os.html

    This modules support on-demand connection. To facilitate, this module maintains a "timeout" which
    is how long the connection may be used. That is independant of the keepAlive which platforms typically
    limit. AWS limits this to 1200 seconds. To keep a connection alive longer than that, we employ a Ping request.
 */

/********************************** Includes **********************************/


#if ME_COM_MQTT
/********************************** Defines ***********************************/

#ifndef MQTT_THROTTLE_MIN
    #define MQTT_THROTTLE_MIN           2 * TPS
#endif
#ifndef MQTT_THROTTLE_MAX
    #define MQTT_THROTTLE_MAX           30 * TPS
#endif
#ifndef MQTT_THROTTLE_DECAY_BASE
    #define MQTT_THROTTLE_DECAY_BASE    2   /** Decay throttle delay by 2ms per second */
#endif
#ifndef MQTT_THROTTLE_DECAY_PERCENT
    #define MQTT_THROTTLE_DECAY_PERCENT 400 /** Decay throttle delay by 0.25% (1/400) per second */
#endif

#ifndef MQTT_RECV_BURST
    #define MQTT_RECV_BURST         (64 * 1024) /** Packet bytes processed before yielding */
#endif
#ifndef MQTT_RECV_PACKET_COST
    #define MQTT_RECV_PACKET_COST   1024        /** Minimum burst charge per packet */
#endif

#define MQTT_HTONS(s) htons(s)
#define MQTT_NTOHS(s) ntohs(s)
#define MQTT_WAIT_TIMEOUT (15 * TPS)

#if ME_R_DEBUG_LOGGING
static cchar *packetTypes[] = {
    "Unknown packet type",
    "Connect",
    "Connect Ack",
    "Publish",
    "Publish Ack",
    "Publish Rec",
    "Publish Rel",
    "Publish Comp",
    "Subscribe",
    "Subscribe Ack",
    "Unsubscribe",
    "Unsubscribe Ack",
    "Ping",
    "Ping Ack",
    "Disconnect",
};
#endif

/*********************************** Locals ***********************************/

#define MQTT_BITFIELD_RULE_VIOLOATION(bitfield, rule_value, rule_mask) ((bitfield ^ rule_value)&rule_mask)

struct {
    cuchar typeIsValid[16];
    cuchar requiredFlags[16];
    cuchar requiredFlagsMask[16];
} MqttHdr_rules = {
    {
        // boolean value, true if type is valid
        0x00, // MQTT_PACKET_RESERVED
        0x01, // MQTT_PACKET_CONNECT
        0x01, // MQTT_PACKET_CONN_ACK
        0x01, // MQTT_PACKET_PUBLISH
        0x01, // MQTT_PACKET_PUB_ACK
        0x01, // MQTT_PACKET_PUB_REC
        0x01, // MQTT_PACKET_PUB_REL
        0x01, // MQTT_PACKET_PUB_COMP
        0x01, // MQTT_PACKET_SUB
        0x01, // MQTT_PACKET_SUB_ACK
        0x01, // MQTT_PACKET_UNSUB
        0x01, // MQTT_PACKET_UNSUB_ACK
        0x01, // MQTT_PACKET_PING
        0x01, // MQTT_PACKET_PING_ACK
        0x01, // MQTT_PACKET_DISCONNECT
        0x00  // MQTT_PACKET_RESERVED
    },
    {
        // flags that must be set for the associated control type
        0x00, // MQTT_PACKET_RESERVED
        0x00, // MQTT_PACKET_CONNECT
        0x00, // MQTT_PACKET_CONN_ACK
        0x00, // MQTT_PACKET_PUBLISH
        0x00, // MQTT_PACKET_PUB_ACK
        0x00, // MQTT_PACKET_PUB_REC
        0x02, // MQTT_PACKET_PUB_REL
        0x00, // MQTT_PACKET_PUB_COMP
        0x02, // MQTT_PACKET_SUB
        0x00, // MQTT_PACKET_SUB_ACK
        0x02, // MQTT_PACKET_UNSUB
        0x00, // MQTT_PACKET_UNSUB_ACK
        0x00, // MQTT_PACKET_PING
        0x00, // MQTT_PACKET_PING_ACK
        0x00, // MQTT_PACKET_DISCONNECT
        0x00  // MQTT_PACKET_RESERVED
    },
    {
        // mask of flags that must be specific values for the associated control type
        0x00, // MQTT_PACKET_RESERVED
        0x0F, // MQTT_PACKET_CONNECT
        0x0F, // MQTT_PACKET_CONN_ACK
        0x00, // MQTT_PACKET_PUBLISH
        0x0F, // MQTT_PACKET_PUB_ACK
        0x0F, // MQTT_PACKET_PUB_REC
        0x0F, // MQTT_PACKET_PUB_REL
        0x0F, // MQTT_PACKET_PUB_COMP
        0x0F, // MQTT_PACKET_SUB
        0x0F, // MQTT_PACKET_SUB_ACK
        0x0F, // MQTT_PACKET_UNSUB
        0x0F, // MQTT_PACKET_UNSUB_ACK
        0x0F, // MQTT_PACKET_PING
        0x0F, // MQTT_PACKET_PING_ACK
        0x0F, // MQTT_PACKET_DISCONNECT
        0x00  // MQTT_PACKET_RESERVED
    }
};

/*********************************** Forwards *********************************/

static MqttMsg *allocMsg(Mqtt *mq, uint type, int id, size_t size);
static MqttTopic *allocTopic(Mqtt *mq, MqttCallback callback, cchar *topic, MqttWaitFlags wait);
static void dequeueMsg(Mqtt *mq, MqttMsg *msg);
static cchar *findMaster(Mqtt *mq, cchar *topic);
static MqttMsg *findMsg(Mqtt *mq, MqttPacketType type, int id);
static MqttMsg *findSent(Mqtt *mq, MqttPacketType type, int id);
static int countMsgs(Mqtt *mq, MqttPacketType type);
static void freeMsg(MqttMsg *msg);
static void freeTopics(Mqtt *mq, cchar *topic, cchar *prefix);
static void freeTopic(MqttTopic *tp);
static int getId(Mqtt *mq);
static int getStringLen(cchar *s);
static MqttTopic *getTopic(Mqtt *mq, MqttRecv *topic);
static void idleCheck(Mqtt *mq);
static void incomingMsg(MqttRecv *rp);
static bool matchTopic(MqttTopic *tp, cchar **segments);
static void notify(Mqtt *mq, int event);
static void onConnected(Mqtt *mq);
static int packHdr(Mqtt *mq, uchar *bp, MqttHdr *hdr);
static int packString(uchar *bp, cchar *str);
static int packUnit16(uchar *bp, uint16 integer);
static MqttMsg *packPub(Mqtt *mq, MqttPacketType type, int id);
static void processMqtt(Mqtt *mq);
static int processRecvMsg(Mqtt *mq, MqttRecv *rp);
static int processSentMsg(Mqtt *mq, MqttMsg *msg);
static int pubAck(Mqtt *mq, int id);
static int pubComp(Mqtt *mq, int id);
static int pubRec(Mqtt *mq, int id);
static int pubRel(Mqtt *mq, MqttMsg *pub);
static int publish(Mqtt *mq, cvoid *buf, size_t bufsize, int qos, MqttWaitFlags wait, int retain, cchar *topic);
static void queueMsg(Mqtt *mq, MqttMsg *msg, uchar *end);
static int recvMsgs(Mqtt *mq);
static void resumeFibers(Mqtt *mq);
static int sendMsgs(Mqtt *mq);
static int setError(Mqtt *mq, int error, cchar *fmt, ...);
static void setState(Mqtt *mq, MqttMsg *msg, int state);
static cchar **splitTopic(cchar *topic, size_t topicLen, char **segbuf);
static int subscribe(Mqtt *mq, MqttCallback callback, int maxQos, MqttWaitFlags wait, cchar *topic);
static void trimMasterTopic(char *topic);
static bool underMaster(cchar *topic, cchar *master);
static int unpackConn(Mqtt *mq, MqttRecv *rp, cuchar *bp);
static int unpackPublish(Mqtt *mq, MqttRecv *rp, cuchar *bp);
static int unpackPub(Mqtt *mq, MqttRecv *rp, cuchar *bp);
static int unpackResp(Mqtt *mq, MqttRecv *rp);
static int unpackRespHdr(Mqtt *mq, MqttRecv *rp);
static int unpackSuback(Mqtt *mq, MqttRecv *rp, cuchar *bp);
static int unpackUnsubAck(Mqtt *mq, MqttRecv *rp, cuchar *bp);
static uint16 unpackUint16(cuchar *bp);
static bool validateTopic(cchar *topic, bool publishing);
static void waitForFibers(Mqtt *mq);
static void freeMqtt(Mqtt *mq);
static void hold(Mqtt *mq);
static bool release(Mqtt *mq);
static int waitUntil(Mqtt *mq, MqttMsg *msg, MqttWaitFlags state);

/************************************* Code ***********************************/

PUBLIC Mqtt *mqttAlloc(cchar *clientId, MqttEventProc proc)
{
    Mqtt *mq;

    if (clientId == NULL || *clientId == '\0' || slen(clientId) > MQTT_MAX_CLIENT_ID_SIZE) {
        return NULL;
    }
    mq = rAllocType(Mqtt);
    mq->buf = rAllocBuf(MQTT_BUF_SIZE);
    mq->topics = rAllocList(0, 0);
    mq->id = sclone(clientId);
    mq->proc = proc;
    mq->head.next = mq->head.prev = &mq->head;
    mq->msgTimeout = MQTT_MSG_TIMEOUT;
    mq->maxMessage = MQTT_MAX_MESSAGE_SIZE;
    mq->maxQueue = MQTT_MAX_QUEUE;
    mq->mask = R_READABLE;
    mq->lastActivity = rGetTicks();
    mq->masterTopics = rAllocList(0, R_DYNAMIC_VALUE);
    mq->keepAlive = MQTT_KEEP_ALIVE;
    mq->timeout = MQTT_TIMEOUT;
    return mq;
}

PUBLIC void mqttFree(Mqtt *mq)
{
    if (!mq || mq->freeing) return;

    if (mq->holds > 0) {
        //  Defer destruction requested by callbacks until the holder releases the instance
        mq->freeing = 1;
        mq->error = R_ERR_CANT_COMPLETE;
        //  The caller owns the socket and may free it once this returns: the deferred teardown must not reach it
        if (mq->sock && mq->sock->wait) {
            rSetWaitMask(mq->sock->wait, 0, 0);
        }
        mq->sock = NULL;
        return;
    }
    freeMqtt(mq);
}

static void freeMqtt(Mqtt *mq)
{
    /*
        Mark the client dead before resuming its waiters. A resumed fiber may call mqttFree again or
        retry the failed operation, and neither may reach this instance once it is being freed.
     */
    mq->freeing = 1;
    if (!mq->error) {
        mq->error = R_ERR_CANT_COMPLETE;
    }
    if (mq->sock && mq->sock->wait) {
        rSetWaitMask(mq->sock->wait, 0, 0);
    }
    resumeFibers(mq);
    waitForFibers(mq);
    //  Drop anything the unwinding waiters queued, and the wait mask they may have re-armed
    resumeFibers(mq);
    if (mq->sock && mq->sock->wait) {
        rSetWaitMask(mq->sock->wait, 0, 0);
    }
    if (mq->connectEvent) {
        rStopEvent(mq->connectEvent);
        mq->connectEvent = 0;
    }
    if (mq->keepAliveEvent) {
        rStopEvent(mq->keepAliveEvent);
    }
    freeTopics(mq, NULL, NULL);
    rFreeBuf(mq->buf);
    rFreeList(mq->topics);
    rFreeList(mq->masterTopics);
    rFree(mq->errorMsg);
    rFree(mq->willMsg);
    rFree(mq->willTopic);
    rFree(mq->username);
    rFree(mq->password);
    rFree(mq->id);
    // Just for debugging
    mq->destroyed = 1;
    rFree(mq);
}

/*
    Hold the instance while running application code that may call mqttFree
 */
static void hold(Mqtt *mq)
{
    mq->holds++;
}

/*
    Return false if releasing the hold freed the instance.
 */
static bool release(Mqtt *mq)
{
    if (--mq->holds == 0 && mq->freeing) {
        freeMqtt(mq);
        return 0;
    }
    return 1;
}

/*
    Resume all fibers waiting for a message to be sent or acknowledged. Does not yield: a resumed
    fiber runs only when the caller next yields, so the caller keeps exclusive use of mq.
 */
static void resumeFibers(Mqtt *mq)
{
    MqttMsg *msg, *next;

    if (!mq) {
        return;
    }
    for (msg = mq->head.next; msg != &mq->head; msg = next) {
        next = msg->next;
        if (msg->fiber) {
            rResumeFiber(msg->fiber, (void*) (ssize) R_ERR_NOT_CONNECTED);
        }
        msg->wait = 0;
        dequeueMsg(mq, msg);
    }
}

/*
    Wait for the fibers resumed above to unwind before the memory they use goes away. This yields,
    so only a caller that is about to free mq may use it: a resumed fiber can free mq itself.
 */
static void waitForFibers(Mqtt *mq)
{
    int i;

    if (!mq) {
        return;
    }
    for (i = 0; i < 100 && mq->fiberCount > 0; i++) {
        rSleep(0);
    }
}

/*
    Process MQTT events. Called by the wait handler on the socket.
    On errors, notify users and resume all waiting fibers.
 */
static void processMqtt(Mqtt *mq)
{
    ssize mask;

    if (!mq) {
        return;
    }
    mask = (int) (ssize) (rGetFiber()->result);
    if (mq->busy) {
        /*
            A receive or a callback on the processing fiber yielded and the socket became ready
            again. Running a second receive now would move mq->buf under the parked parser and the
            MqttRecv that points into it. Have the running instance go round again instead.
         */
        mq->rerun = 1;
        return;
    }
    hold(mq);
    mq->busy = 1;
    do {
        mq->rerun = 0;
        if (mq->sock) {
            if (mask & R_READABLE) {
                recvMsgs(mq);
            }
            /*
                Send whatever is queued, including acknowledgements queued while receiving above.
                Waiting for a writable event stalls those: the socket is already writable, so there is
                no transition to wait for. sendMsgs asks for a writable event if a write is partial.
             */
            if (!mq->error && mqttMsgsToSend(mq)) {
                sendMsgs(mq);
            }
        } else {
            setError(mq, R_ERR_NETWORK, "Socket closed");
        }
        mask = R_READABLE;
    } while (mq->rerun && !mq->error && !mq->freeing);
    mq->busy = 0;

    if (mq->freeing) {
        //  Freed while a receive or a callback yielded: the last holder finishes the teardown
        release(mq);
        return;
    }
    if (mq->error) {
        /*
            The connection is finished. Stop the wait handler so this runs once, then tell the
            application exactly once. Do not wait for the resumed fibers here: one of them is the
            caller of the failed operation and it may free mq as soon as it runs.
         */
        resumeFibers(mq);
        mq->processing = 0;
        mq->connected = 0;
        if (mq->sock && mq->sock->wait) {
            rSetWaitMask(mq->sock->wait, 0, 0);
        }
        if (rGetState() <= R_STOPPING && !mq->freeing) {
            notify(mq, MQTT_EVENT_DISCONNECT);
        }
    } else {
        mask = R_READABLE | (mqttMsgsToSend(mq) ? R_WRITABLE : 0);
        if (mq->sock && mq->sock->wait) {
            rSetWaitMask(mq->sock->wait, mask, rGetTicks() + MQTT_WAIT_TIMEOUT);
        }
    }
    release(mq);
}

PUBLIC int mqttSetCredentials(Mqtt *mq, cchar *username, cchar *password)
{
    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    if (slen(username) > MQTT_MAX_USERNAME_SIZE) {
        return R_ERR_BAD_ARGS;
    }
    if (slen(password) > MQTT_MAX_PASSWORD_SIZE) {
        return R_ERR_BAD_ARGS;
    }
    rFree(mq->password);
    rFree(mq->username);
    mq->password = sclone(password);
    mq->username = sclone(username);
    return 0;
}

PUBLIC int mqttConnect(Mqtt *mq, RSocket *sock, int flags, MqttWaitFlags wait)
{
    MqttMsg *msg;
    MqttHdr hdr;
    cchar   *id;
    uchar   *bp;
    size_t  length;
    ssize   rc;

    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    if (!sock || mq->freeing) {
        return R_ERR_BAD_ARGS;
    }
    flags = flags & ~(MQTT_CONNECT_RESERVED);
    mq->sock = sock;
    mq->connected = 0;
    //  A partial packet belongs to the previous connection.
    rFlushBuf(mq->buf);

    id = mq->id ? mq->id : "";
    mq->error = 0;
    rFree(mq->errorMsg);
    mq->errorMsg = 0;
    hdr.type = MQTT_PACKET_CONNECT;
    hdr.flags = 0x00;

    if (id[0] == '\0' && !(flags & MQTT_CONNECT_CLEAN_SESSION)) {
        // Clean session if empty id
        return setError(mq, R_ERR_BAD_SESSION, "Missing client ID");
    }

    /*
        Size of variable portion: 10 + string + topic + will message + user name + password
     */
    length = 10;
    rc = getStringLen(id);
    if (rc < 0) {
        return R_ERR_BAD_ARGS;
    }
    length += (size_t) rc;

    if (mq->willTopic && mq->willMsg) {
        flags |= MQTT_CONNECT_WILL_FLAG;
        rc = getStringLen(mq->willTopic);
        if (rc < 0) {
            return R_ERR_BAD_ARGS;
        }
        length += (size_t) rc;
        length += 2 + (size_t) mq->willMsgSize;

        if ((flags & 0x18) == 0x18) {
            // bitwise equality with QoS 3 (invalid)
            rTrace("mqtt", "Bad will QoS in connect flags 0x%x", flags);
            return R_ERR_BAD_ARGS;
        }
    } else {
        // there is no will so set all will flags to zero
        flags &= ~MQTT_CONNECT_WILL_FLAG;
        flags &= ~0x18;
        flags &= ~MQTT_CONNECT_WILL_RETAIN;
    }

    if (mq->username && *mq->username) {
        flags |= MQTT_CONNECT_USER_NAME;
        rc = getStringLen(mq->username);
        if (rc < 0) {
            return R_ERR_BAD_ARGS;
        }
        length += (size_t) rc;
    } else {
        flags &= ~MQTT_CONNECT_USER_NAME;
    }

    if (mq->password && *mq->password) {
        flags |= MQTT_CONNECT_PASSWORD;
        rc = getStringLen(mq->password);
        if (rc < 0) {
            return R_ERR_BAD_ARGS;
        }
        length += (size_t) rc;
    } else {
        flags &= ~MQTT_CONNECT_PASSWORD;
    }
    hdr.length = (uint) length;

    if ((msg = allocMsg(mq, MQTT_PACKET_CONNECT, 0, length)) == 0) {
        return R_ERR_MEMORY;
    }
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return (int) rc;
    }
    bp += rc;

    *bp++ = 0x00;
    *bp++ = 0x04;
    *bp++ = (uchar) 'M';
    *bp++ = (uchar) 'Q';
    *bp++ = (uchar) 'T';
    *bp++ = (uchar) 'T';
    *bp++ = MQTT_PROTOCOL_LEVEL;
    *bp++ = flags;

    /*
        We implement on-demand connections and flexible keep alive
        Set the server side up to the max keep alive
     */
    bp += packUnit16(bp, (int) (mq->keepAlive / TPS));
    //  The string lengths were validated above
    bp += packString(bp, id);

    if (flags & MQTT_CONNECT_WILL_FLAG) {
        bp += packString(bp, mq->willTopic);
        bp += packUnit16(bp, (uint16) mq->willMsgSize);
        memcpy(bp, mq->willMsg, mq->willMsgSize);
        bp += mq->willMsgSize;
    }
    if (flags & MQTT_CONNECT_USER_NAME) {
        bp += packString(bp, mq->username);
    }
    if (flags & MQTT_CONNECT_PASSWORD) {
        bp += packString(bp, mq->password);
    }
    if (!mq->processing) {
        rSetWaitHandler(mq->sock->wait, (RWaitProc) processMqtt, mq, R_IO, rGetTicks() + MQTT_WAIT_TIMEOUT, 0);
        mq->processing = 1;
    }
    queueMsg(mq, msg, bp);

    if (wait & MQTT_WAIT_ACK) {
        waitUntil(mq, msg, wait);
        if (!mq->connected) {
            return R_ERR_CANT_CONNECT;
        }
        onConnected(mq);
    } else {
        //  Not waiting for the CONNACK: the connection is completed when it arrives
        if (waitUntil(mq, msg, wait) < 0) {
            return R_ERR_CANT_CONNECT;
        }
    }
    return 0;
}

/*
    The broker accepted the connection. Start the keep-alive timer and tell the application.
 */
static void onConnected(Mqtt *mq)
{
    Ticks delay;

    if (!mq) {
        return;
    }
    //  This event has fired, so there is nothing left to stop
    mq->connectEvent = 0;

    if (!mq->connected || mq->error || mq->freeing) {
        return;
    }
    if (mq->keepAliveEvent) {
        rStopEvent(mq->keepAliveEvent);
    }
    delay = min(mq->keepAlive, mq->timeout);
    mq->keepAliveEvent = rStartEvent((REventProc) idleCheck, mq, delay);
    notify(mq, MQTT_EVENT_CONNECTED);
}

static void idleCheck(Mqtt *mq)
{
    Ticks delay, elapsed;

    if (!mq) return;
    /*
        This event has fired, so there is nothing left to stop. Every reschedule below is saved
        here: an untracked event outlives mqttFree and then runs on freed memory.
     */
    mq->keepAliveEvent = 0;

    if (!mq->sock || mq->error) return;

    elapsed = rGetTicks() - mq->lastActivity + 1;
    if (elapsed >= mq->timeout) {
        rInfo("mqtt", "Idle connection has timed out");
        notify(mq, MQTT_EVENT_TIMEOUT);

    } else {
        if (elapsed >= mq->keepAlive) {
            rTrace("mqtt", "Keeping connection alive with ping");
            mqttPing(mq);
        }
        delay = max(min(mq->keepAlive, mq->timeout) - elapsed, TPS);
        mq->keepAliveEvent = rStartEvent((REventProc) idleCheck, mq, delay);
    }
}

/*
    Notify the caller of an event
 */
static void notify(Mqtt *mq, int event)
{
    if (mq->proc) {
        (mq->proc)(mq, event);
    }
}

/*
    Attach to a socket. If already attached, all good. If not, notify the caller to attach.
 */
static bool onDemandAttach(Mqtt *mq)
{
    if (mq->sock) {
        return 1;
    }
    /*
        The caller should call mqttConnect which defines mq->sock
     */
    rDebug("mqtt", "Attaching socket");
    hold(mq);
    notify(mq, MQTT_EVENT_ATTACH);
    if (!release(mq) || mq->freeing || !mq->sock) {
        return 0;
    }
    return 1;
}

static int waitUntil(Mqtt *mq, MqttMsg *msg, MqttWaitFlags wait)
{
    ssize result;

    assert(!rIsMain());

    if (!mq || !msg || !mq->sock) {
        return R_ERR_NOT_CONNECTED;
    }
    if (!(wait & (MQTT_WAIT_SENT | MQTT_WAIT_ACK))) {
        return 0;
    }
    if (wait & MQTT_WAIT_ACK) {
        wait &= ~MQTT_WAIT_SENT;
    }
    msg->wait = wait;
    msg->hold = 1;
    msg->fiber = rGetFiber();
    mq->fiberCount++;

    result = (ssize) rYieldFiber(0);

    msg->fiber = NULL;
    mq->fiberCount--;
    msg->hold = 0;

    /*
        A message dequeued while waiting (acknowledged, or dropped on an error) has no other
        reference. One still queued after a wait-for-sent is awaiting its acknowledgement and is
        freed when that dequeues it.
     */
    if (msg->next == NULL) {
        freeMsg(msg);
    } else {
        msg->wait = 0;
    }
    if (result < 0) {
        return (int) result;
    }
    return 0;
}

PUBLIC int mqttPublish(Mqtt *mq, cvoid *buf, size_t bufsize, int qos, MqttWaitFlags wait, cchar *topic, ...)
{
    va_list ap;
    char    topicBuf[MQTT_MAX_TOPIC_SIZE];
    ssize   len;

    if (mq == 0) {
        rTrace("mqtt", "Publish on bad Mqtt object");
        return R_ERR_BAD_ARGS;
    }
    if (!buf) {
        rTrace("mqtt", "Publish with null buffer");
        return R_ERR_BAD_ARGS;
    }
    if (topic == 0 || *topic == '\0' || isspace((int) *topic)) {
        rTrace("mqtt", "Publish with null or empty topic");
        return R_ERR_BAD_ARGS;
    }
    if (mq->error) {
        return mq->error;
    }
    va_start(ap, topic);
    len = rVsnprintf(topicBuf, sizeof(topicBuf), topic, ap);
    va_end(ap);

    if (len < 0 || len >= (ssize) sizeof(topicBuf)) {
        rTrace("mqtt", "Bad topic");
        return R_ERR_BAD_ARGS;
    }
    return publish(mq, buf, bufsize, qos, wait, 0, topicBuf);
}

PUBLIC int mqttPublishRetained(Mqtt *mq, cvoid *buf, size_t bufsize, int qos, MqttWaitFlags wait, cchar *topic, ...)
{
    va_list ap;
    char    topicBuf[MQTT_MAX_TOPIC_SIZE];
    ssize   len;

    if (mq == 0) {
        rTrace("mqtt", "Publish on bad Mqtt object");
        return R_ERR_BAD_ARGS;
    }
    if (topic == 0 || *topic == '\0' || isspace((int) *topic)) {
        rTrace("mqtt", "Publish with null or empty topic");
        return R_ERR_BAD_ARGS;
    }
    if (!buf) {
        rTrace("mqtt", "Publish with null buffer");
        return R_ERR_BAD_ARGS;
    }
    if (mq->error) {
        return mq->error;
    }
    va_start(ap, topic);
    len = rVsnprintf(topicBuf, sizeof(topicBuf), topic, ap);
    va_end(ap);
    if (len < 0 || len >= (ssize) sizeof(topicBuf)) {
        rTrace("mqtt", "Topic is too big");
        return R_ERR_BAD_ARGS;
    }
    return publish(mq, buf, bufsize, qos, wait, MQTT_RETAIN, topicBuf);
}

static int publish(Mqtt *mq, cvoid *buf, size_t bufsize, int qos, MqttWaitFlags wait, int retain, cchar *topic)
{
    MqttMsg *msg;
    MqttHdr hdr;
    Ticks   decay, elapsed, now;
    uchar   *bp;
    ssize   length;
    int     flags, id, rc;

    if (!mq || !buf || !topic) {
        return R_ERR_BAD_ARGS;
    }
    if (!onDemandAttach(mq)) {
        return R_ERR_CANT_WRITE;
    }
    if (!mq->connected) {
        return R_ERR_NOT_CONNECTED;
    }
    if (mqttGetQueueCount(mq) >= mq->maxQueue) {
        return R_ERR_TOO_MANY;
    }
    if ((id = getId(mq)) < 0) {
        return R_ERR_CANT_COMPLETE;
    }
    if (topic == NULL || *topic == '\0' || isspace((int) *topic) || slen(topic) > MQTT_MAX_TOPIC_SIZE) {
        return R_ERR_BAD_NULL;
    }
    flags = (retain ? MQTT_RETAIN : 0) | (qos << 1 & 0x6);
    if (qos < 0 || qos >= 3) {
        return R_ERR_BAD_ARGS;
    }
    if (qos == 0) {
        wait &= ~MQTT_WAIT_ACK;
    }
    // LEGACY (negative bufsize). Keep == 0
    if ((ssize) bufsize <= 0 && buf) {
        bufsize = slen(buf);
    }
    if (bufsize > (size_t) mq->maxMessage) {
        return R_ERR_WONT_FIT;
    }
    hdr.flags = flags;
    hdr.type = MQTT_PACKET_PUBLISH;

    if (!validateTopic(topic, 1)) {
        rTrace("mqtt", "Bad publish topic \"%s\"", topic);
        return R_ERR_BAD_ARGS;
    }
    length = getStringLen(topic);
    if (qos > 0) {
        //  Add room for the packet ID for retransmits
        length += 2;
    }
    length += (int) bufsize;
    hdr.length = (uint) length;

    if ((msg = allocMsg(mq, hdr.type, id, (size_t) length)) == 0) {
        return R_ERR_MEMORY;
    }
    msg->qos = qos;
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return (int) rc;
    }
    bp += rc;
    bp += packString(bp, topic);
    if (qos > 0) {
        bp += packUnit16(bp, id);
    }
    memcpy(bp, buf, bufsize);
    bp += bufsize;

    if (mq->throttle > 0) {
        now = rGetTicks();
        /*
            Decay by 0.25% of throttle delay each second, plus 2ms per second
            This will cause a decay of ~15% each minute
         */
        elapsed = (now - mq->throttleLastPub + TPS - 1);

        decay = (mq->throttle * (elapsed / TPS) / MQTT_THROTTLE_DECAY_PERCENT) +
                (elapsed * MQTT_THROTTLE_DECAY_BASE / TPS);

        if (mq->throttle) {
            rTrace("mqtt", "Delay sending message for %lld ms", mq->throttle);
            hold(mq);
            rSleep(mq->throttle);
            if (!release(mq) || mq->freeing || mq->error) {
                freeMsg(msg);
                return R_ERR_CANT_COMPLETE;
            }
        } else {
            rInfo("mqtt", "Throttling restrictions lifted");
        }
        mq->throttle -= decay;
        if (mq->throttle < 0) {
            mq->throttle = 0;
        }
        mq->throttleLastPub = now;
    }
    queueMsg(mq, msg, bp);
    rDebug("mqtt", "Publish message to \"%s\"", topic);
    return waitUntil(mq, msg, wait);
}

/*
    Throttle excessive sending load.
    NOTICE: the terms of service require that this code not be removed or disabled.
 */
PUBLIC void mqttThrottle(Mqtt *mq)
{
    Ticks now;

    if (!mq) {
        return;
    }
    /*
        Throttle rising exponentially
     */
    now = rGetTicks();
    mq->throttle = max(mq->throttle * 2, mq->throttle + MQTT_THROTTLE_MIN);
    mq->throttleMark = now;
    mq->throttleLastPub = now;
    if (mq->throttle > MQTT_THROTTLE_MAX) {
        mq->throttle = MQTT_THROTTLE_MAX;
    }
    rTrace("mqtt", "Device sending too much data, sending throttled for %lld ms", mq->throttle);
}

/*
    Perform a master subscription. Subsequent subscriptions using this topic as a prefix will
    not incurr an MQTT protocol subscription. Ideal to minimize the number of network subscriptions.
 */
PUBLIC int mqttSubscribeMaster(Mqtt *mq, int maxQos, MqttWaitFlags wait, cchar *fmt, ...)
{
    va_list ap;
    char    *topic;
    int     rc;

    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    va_start(ap, fmt);
    topic = sfmtv(fmt, ap);
    va_end(ap);

    if (!validateTopic(topic, 0)) {
        rTrace("mqtt", "Bad master topic \"%s\"", topic);
        rFree(topic);
        return R_ERR_BAD_ARGS;
    }
    rTrace("mqtt", "Define master MQTT subscription \"%s\"", topic);

    if ((rc = mqttSubscribe(mq, NULL, maxQos, wait, "%s", topic)) == 0) {
        trimMasterTopic(topic);
        //  The masterTopics list will own the topic memory and will free when exiting.
        rAddItem(mq->masterTopics, topic);
    } else {
        rFree(topic);
    }
    return rc;
}

/*
    Reduce a master topic filter to the prefix it covers: "device/#" and "device/+" become "device"
 */
static void trimMasterTopic(char *topic)
{
    size_t len;

    len = slen(topic);
    if (len > 1 && (sends(topic, "/+") || sends(topic, "/#"))) {
        topic[len - 2] = '\0';
    }
}

/*
    True if the topic is the master prefix or lies under it at a level boundary
 */
static bool underMaster(cchar *topic, cchar *master)
{
    size_t len;

    len = slen(master);
    return sstarts(topic, master) && (topic[len] == '/' || topic[len] == '\0');
}

static cchar *findMaster(Mqtt *mq, cchar *topic)
{
    cchar *master;
    int   next;

    for (ITERATE_ITEMS(mq->masterTopics, master, next)) {
        if (underMaster(topic, master)) {
            return master;
        }
    }
    return NULL;
}

PUBLIC int mqttSubscribe(Mqtt *mq, MqttCallback callback, int maxQos, MqttWaitFlags wait, cchar *fmt, ...)
{
    MqttTopic *tp;
    va_list   ap;
    cchar     *master;
    char      topic[MQTT_MAX_TOPIC_SIZE];
    ssize     len;
    int       rc;

    if (mq == 0) {
        rTrace("mqtt", "Subscribe on bad Mqtt object");
        return R_ERR_BAD_ARGS;
    }
    if (mq->error) {
        return mq->error;
    }
    va_start(ap, fmt);
    len = rVsnprintf(topic, sizeof(topic), fmt, ap);
    va_end(ap);

    if (len < 0 || len >= (ssize) sizeof(topic)) {
        rTrace("mqtt", "Topic is too big");
        return R_ERR_BAD_ARGS;
    }
    if (!validateTopic(topic, 0)) {
        rTrace("mqtt", "Bad subscribe topic \"%s\"", topic);
        return R_ERR_BAD_ARGS;
    }
    tp = 0;
    if (callback) {
        if ((tp = allocTopic(mq, callback, topic, wait)) == 0) {
            return R_ERR_MEMORY;
        }
        rAddItem(mq->topics, tp);
        if ((master = findMaster(mq, topic)) != NULL) {
            rDebug("mqtt", "Local subscription to \"%s\" via master \"%s\"", topic, master);
            return 0;
        }
    }
    rc = subscribe(mq, callback, maxQos, wait, topic);
    //  A refused or failed subscription keeps no local record. It is already gone if unsubscribed meanwhile.
    if (rc < 0 && tp && rRemoveItem(mq->topics, tp) >= 0) {
        freeTopic(tp);
    }
    return rc;
}

static int subscribe(Mqtt *mq, MqttCallback callback, int maxQos, MqttWaitFlags wait, cchar *topic)
{
    MqttMsg *msg;
    MqttHdr hdr;
    uchar   *bp;
    int     id, rc;

    (void) callback;

    if (!onDemandAttach(mq)) {
        return R_ERR_CANT_WRITE;
    }
    hdr.type = MQTT_PACKET_SUB;
    hdr.flags = 2;

    /*
        String length + string + QOS
     */
    rc = getStringLen(topic);
    if (rc < 0) {
        return R_ERR_BAD_ARGS;
    }
    hdr.length = 2 + (uint) rc + 1;

    if ((id = getId(mq)) < 0) {
        return R_ERR_CANT_COMPLETE;
    }
    if ((msg = allocMsg(mq, hdr.type, id, hdr.length)) == 0) {
        return R_ERR_MEMORY;
    }
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return rc;
    }
    bp += rc;
    bp += packUnit16(bp, id);
    bp += packString(bp, topic);
    *bp++ = maxQos;
    queueMsg(mq, msg, bp);

    rDebug("mqtt", "Subscribe to \"%s\"", topic);
    return waitUntil(mq, msg, wait);
}

PUBLIC int mqttUnsubscribe(Mqtt *mq, cchar *topic, MqttWaitFlags wait)
{
    cchar *master;

    if (!mq || !topic) {
        return R_ERR_BAD_ARGS;
    }
    if ((master = findMaster(mq, topic)) != NULL) {
        rDebug("mqtt", "Unsubscribe locally from \"%s\" via master \"%s\"", topic, master);
        freeTopics(mq, topic, NULL);
        return 0;
    }
    return mqttUnsubscribeMaster(mq, topic, wait);
}

PUBLIC int mqttUnsubscribeMaster(Mqtt *mq, cchar *topic, MqttWaitFlags wait)
{
    MqttHdr hdr;
    MqttMsg *msg;
    uchar   *bp;
    char    *prefix;
    int     id, index, rc;

    if (!mq || !topic) {
        return R_ERR_BAD_ARGS;
    }
    if (mq->error) {
        return mq->error;
    }
    if (!onDemandAttach(mq)) {
        return R_ERR_CANT_WRITE;
    }
    hdr.type = MQTT_PACKET_UNSUB;
    hdr.flags = 2;
    //  Packet ID + string
    rc = getStringLen(topic);
    if (rc < 0) {
        return R_ERR_BAD_ARGS;
    }
    hdr.length = 2 + (uint) rc;

    if ((id = getId(mq)) < 0) {
        return R_ERR_CANT_COMPLETE;
    }
    if ((msg = allocMsg(mq, hdr.type, id, hdr.length)) == 0) {
        return R_ERR_MEMORY;
    }
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return rc;
    }
    bp += rc;
    bp += packUnit16(bp, id);
    bp += packString(bp, topic);
    queueMsg(mq, msg, bp);

    //  If this was a master subscription, drop it and the local subscriptions it covered
    prefix = sclone(topic);
    trimMasterTopic(prefix);
    if ((index = rLookupStringItem(mq->masterTopics, prefix)) >= 0) {
        rRemoveItemAt(mq->masterTopics, index);
        freeTopics(mq, topic, prefix);
    } else {
        freeTopics(mq, topic, NULL);
    }
    rFree(prefix);

    rDebug("mqtt", "Unsubscribe %s", topic);
    return waitUntil(mq, msg, wait);
}

PUBLIC int mqttPing(Mqtt *mq)
{
    MqttMsg *msg;
    MqttHdr hdr;
    uchar   *bp;
    int     rc;

    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    if (mq->error) {
        return mq->error;
    }
    if (!onDemandAttach(mq)) {
        return R_ERR_CANT_WRITE;
    }
    hdr.type = MQTT_PACKET_PING;
    hdr.flags = 0;
    hdr.length = 0;

    if ((msg = allocMsg(mq, hdr.type, 0, hdr.length)) == 0) {
        return R_ERR_MEMORY;
    }
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return rc;
    }
    bp += rc;
    queueMsg(mq, msg, bp);
    rDebug("mqtt", "Ping");
    return 0;
}

PUBLIC int mqttDisconnect(Mqtt *mq)
{
    MqttHdr hdr;
    MqttMsg *msg;
    uchar   *bp;
    int     rc;

    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    if (!mq->sock) {
        //  No demand attach - no point
        return R_ERR_CANT_WRITE;
    }
    hdr.type = MQTT_PACKET_DISCONNECT;
    hdr.flags = 0;
    hdr.length = 0;

    if ((msg = allocMsg(mq, hdr.type, 0, hdr.length)) == 0) {
        return R_ERR_MEMORY;
    }
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return rc;
    }
    bp += rc;
    queueMsg(mq, msg, bp);
    rTrace("mqtt", "Disconnect");
    return 0;
}

static int pubAck(Mqtt *mq, int id)
{
    MqttMsg *msg;

    if (!mq || !id) {
        return R_ERR_BAD_ARGS;
    }
    msg = packPub(mq, MQTT_PACKET_PUB_ACK, id);
    queueMsg(mq, msg, NULL);
    return 0;
}

static int pubRec(Mqtt *mq, int id)
{
    MqttMsg *msg;

    if (!mq || !id) {
        return R_ERR_BAD_ARGS;
    }
    msg = packPub(mq, MQTT_PACKET_PUB_REC, id);
    queueMsg(mq, msg, NULL);
    return 0;
}

/*
    Send a PUBREL for a QoS 2 publish. The publish is complete once the PUBREL is acknowledged, so
    a fiber waiting on the publish waits on the PUBREL from here.
 */
static int pubRel(Mqtt *mq, MqttMsg *pub)
{
    MqttMsg *msg;

    if (!mq || !pub || !pub->id) {
        return R_ERR_BAD_ARGS;
    }
    if ((msg = packPub(mq, MQTT_PACKET_PUB_REL, pub->id)) == 0) {
        return R_ERR_MEMORY;
    }
    msg->wait = pub->wait;
    msg->fiber = pub->fiber;
    queueMsg(mq, msg, NULL);
    return 0;
}

static int pubComp(Mqtt *mq, int id)
{
    MqttMsg *msg;

    if (!mq || !id) {
        return R_ERR_BAD_ARGS;
    }
    msg = packPub(mq, MQTT_PACKET_PUB_COMP, id);
    queueMsg(mq, msg, NULL);
    return 0;
}

static int sendMsgs(Mqtt *mq)
{
    MqttMsg *msg, *next;
    RFiber  *fiber;
    Ticks   now;
    ssize   written;
    int     wait, rc, send, qos2 = 0;

    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    if (mq->error) {
        //  A connection fatal error has occurred.
        return mq->error;
    }
    now = rGetTicks();

    for (msg = mq->head.next; msg != &mq->head; msg = next) {
        send = 0;
        next = msg->next;

        if (mq->connected || msg->type == MQTT_PACKET_CONNECT) {
            if (msg->state == MQTT_UNSENT) {
                send = 1;
            } else if (msg->state == MQTT_AWAITING_ACK && now > (msg->sent + mq->msgTimeout)) {
                //  Retransmit
                msg->start = msg->buf;
                send = 1;
            }
        }
        /*
            Only send QoS 2 message if there are no inflight QoS 2 PUBLISH messages
         */
        if (msg->type == MQTT_PACKET_PUBLISH && (msg->state == MQTT_UNSENT || msg->state == MQTT_AWAITING_ACK)) {
            if (msg->qos == 2) {
                if (qos2) {
                    send = 0;
                }
                qos2 = 1;
            }
        }
        if (!send) {
            continue;
        }
        assert(msg->start < msg->end);
        mq->lastActivity = rGetTicks();

        written = rWriteSocketSync(mq->sock, msg->start, (size_t) (msg->end - msg->start));

        if (written < 0) {
            rTrace("mqtt", "Error writing to mqtt: %zd", written);
            return setError(mq, R_ERR_NETWORK, "Cannot write to socket: errno %d", rGetOsError());

        } else if (written > 0) {
            rTrace("mqtt", "Wrote %zd bytes to mqtt", written);
            msg->start += written;
        }
        if (msg->start < msg->end) {
            //  Partial send
            mq->mask |= R_WRITABLE;
            break;
        }
        /*
            Whole message has been sent
         */
        msg->sent = now;
        wait = msg->wait;

        if ((rc = processSentMsg(mq, msg)) != 0) {
            return rc;
        }
        if (wait & MQTT_WAIT_SENT && msg->fiber) {
            /*
                The resume is queued, not immediate. Clear the waiter so that a teardown before it
                runs does not queue a second resume of the same fiber.
             */
            fiber = msg->fiber;
            msg->fiber = NULL;
            msg->wait &= ~MQTT_WAIT_SENT;
            rResumeFiber(fiber, 0);
        }
    }
    return 0;
}

static int processSentMsg(Mqtt *mq, MqttMsg *msg)
{
#if ME_R_DEBUG_LOGGING
    rDebug("mqtt", "Sent message \"%s\"", packetTypes[msg->type]);
#endif

    if (!mq || !msg) {
        return R_ERR_BAD_ARGS;
    }
    switch (msg->type) {
    case MQTT_PACKET_PUB_ACK:
    case MQTT_PACKET_PUB_COMP:
    case MQTT_PACKET_DISCONNECT:
        setState(mq, msg, MQTT_COMPLETE);
        break;

    case MQTT_PACKET_PUBLISH:
        if (msg->qos == 0) {
            setState(mq, msg, MQTT_COMPLETE);
        } else {
            setState(mq, msg, MQTT_AWAITING_ACK);
            //  Set the DUP flag in the fixed header for any retransmission [Spec MQTT-3.3.1-1]
            msg->buf[0] |= MQTT_DUP;
        }
        break;

    case MQTT_PACKET_CONNECT:
    case MQTT_PACKET_PUB_REC:
    case MQTT_PACKET_PUB_REL:
    case MQTT_PACKET_SUB:
    case MQTT_PACKET_UNSUB:
    case MQTT_PACKET_PING:
        setState(mq, msg, MQTT_AWAITING_ACK);
        break;

    default:
        return setError(mq, R_ERR_BAD_REQUEST, "Bad request type %d", msg->type);
    }
    return 0;
}

static int recvMsgs(Mqtt *mq)
{
    MqttRecv recv;
    RBuf     *buf;
    ssize    bytes;
    size_t   burst, space;
    int      consumed;

    if (!mq) {
        return R_ERR_BAD_ARGS;
    }
    if (!mq->sock) {
        return R_ERR_CANT_CONNECT;
    }
    buf = mq->buf;
    if (!buf) {
        return R_ERR_BAD_ARGS;
    }
    burst = 0;
    while (!mq->error) {
        /*
            Process every complete packet already buffered before reading again. Reading first
            appends up to the free space for each packet consumed, so a stream of small packets
            grows the buffer without bound.
         */
        if (rGetBufLength(buf) > 0) {
            consumed = unpackResp(mq, &recv);
            if (consumed < 0) {
                return setError(mq, consumed, "Cannot unpack response");
            }
            if (consumed > 0) {
                rAdjustBufStart(buf, consumed);
                processRecvMsg(mq, &recv);
                /*
                    Charge each packet a minimum cost so that a stream of small packets yields too.
                    processMqtt holds mq and refuses reentry while busy, so mq and its buffer
                    survive the yield.
                 */
                burst += max((size_t) consumed, MQTT_RECV_PACKET_COST);
                if (mq->deliveries >= MQTT_MAX_DELIVERIES) {
                    //  Stop reading until subscribers catch up, so TCP flow control paces the broker
                    if (mq->sock && mq->sock->wait) {
                        rSetWaitMask(mq->sock->wait, mqttMsgsToSend(mq) ? R_WRITABLE : 0, 0);
                    }
                    mq->receiver = rGetFiber();
                    rYieldFiber(0);
                    burst = 0;
                    if (mq->freeing || !mq->sock) {
                        break;
                    }
                } else if (burst >= MQTT_RECV_BURST) {
                    burst = 0;
                    rSleep(0);
                    if (mq->freeing || !mq->sock) {
                        break;
                    }
                }
                continue;
            }
        }
        //  Move a partial packet to the start rather than growing past it. Flushes when empty.
        rCompactBuf(buf);
        space = rGetBufSpace(buf);
        if (space < MQTT_BUF_SIZE) {
            if (rGrowBuf(buf, MQTT_BUF_SIZE) < 0) {
                return setError(mq, R_ERR_MEMORY, "Cannot grow receive buffer");
            }
            space = rGetBufSpace(buf);
        }
        /*
            Append at the end of the buffer: a partial packet may be held at the start.
            Reserve a byte for the trailing null so that adding it can never grow the buffer and
            free the block that the unpacked MqttRecv points into.
         */
        bytes = rReadSocketSync(mq->sock, rGetBufEnd(buf), space - 1);
        if (bytes < 0) {
            return setError(mq, R_ERR_NETWORK, "Cannot read from socket, errno %d", rGetOsError());
        }
        if (bytes == 0) {
            /*
                The socket is drained. An edge-triggered notifier does not report bytes that were
                already queued, so the loop must read until it empties rather than wait on a
                partial packet.
             */
            break;
        }
        rDebug("mqtt", "Read %zd bytes from mqtt", bytes);
        rAdjustBufEnd(buf, bytes);
        //  A null helps debugging. Not required as dataSize determines data length.
        //  Must precede the unpack: MqttRecv holds pointers into this buffer.
        rAddNullToBuf(buf);
        mq->lastActivity = rGetTicks();
    }
    return mq->error;
}

static int processRecvMsg(Mqtt *mq, MqttRecv *rp)
{
    MqttMsg   *msg;
    MqttRecv  *arg;
    MqttTopic *tp;
    RFiber    *fiber;
    char      topicBuf[MQTT_MAX_TOPIC_SIZE + 1], *topic, *saved;
    int       rc, result, wait;

    if (!mq || !rp) {
        return R_ERR_BAD_ARGS;
    }
#if ME_R_DEBUG_LOGGING
    if (0 < rp->hdr.type && rp->hdr.type < sizeof(packetTypes) / sizeof(char**)) {
        rDebug("mqtt", "Receive message \"%s\"", packetTypes[rp->hdr.type]);
    }
#endif
    rc = 0;

    switch (rp->hdr.type) {
    case MQTT_PACKET_CONN_ACK:
        msg = findSent(mq, MQTT_PACKET_CONNECT, -1);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Cannot find connect message to acknowledge");
            break;
        }
        wait = msg->wait;
        fiber = msg->fiber;
        if (rp->code == MQTT_CONNACK_ACCEPTED) {
            mq->connected = 1;
            if (!(wait & MQTT_WAIT_ACK)) {
                //  Nobody is waiting for the CONNACK: complete the connection from here
                mq->connectEvent = rStartEvent((REventProc) onConnected, mq, 0);
            }
        } else {
            mq->connected = 0;
            if (rp->code == MQTT_CONNACK_REFUSED_IDENTIFIER_REJECTED) {
                rc = setError(mq, R_ERR_CANT_COMPLETE, "Connection refused due to client ID");
            } else {
                rc = setError(mq, R_ERR_CANT_CONNECT, "Connection refused");
            }
        }
        setState(mq, msg, MQTT_COMPLETE);

        if (wait & MQTT_WAIT_ACK) {
            rResumeFiber(fiber, (void*) 0);
        }
        break;

    case MQTT_PACKET_PUBLISH:
        // Prepare response: only for QOS 1 or 2 (PUB_ACK vs PUBREC)
        if (rp->qos == 1) {
            rc = pubAck(mq, rp->id);
            if (rc != 0) {
                setError(mq, rc, "Cannot send ack for message");
                break;
            }

        } else if (rp->qos == 2) {
            // check if this is a duplicate
            if (findMsg(mq, MQTT_PACKET_PUB_REC, rp->id) != NULL) {
                break;
            }
            if (countMsgs(mq, MQTT_PACKET_PUB_REC) >= MQTT_MAX_INFLIGHT) {
                rc = setError(mq, R_ERR_TOO_MANY, "Too many unreleased QoS 2 messages");
                break;
            }
            rc = pubRec(mq, rp->id);
            if (rc != 0) {
                setError(mq, rc, "Cannot send rec for message");
                break;
            }
        }
        if ((tp = getTopic(mq, rp)) == 0) {
            rTrace("mqtt", "Ignoring %zu byte message, not subscribed to %.*s", rp->dataSize, (int) rp->topicSize,
                   rp->topic);
            break;
        }
        if (tp->callback) {
            /*
                Asynchronously notify the subscriber
                The received message struct is on the stack, so must copy message and data.
             */
            rp->mq = mq;
            rp->matched = tp;
            if (tp->wait & MQTT_WAIT_FAST) {
                /*
                    In the receive buffer the topic is followed by the packet id or payload, so give the
                    callback a terminated copy. NOTE: rp->data is not null terminated.
                 */
                topic = rp->topicSize < sizeof(topicBuf) ? topicBuf : rAlloc(rp->topicSize + 1);
                memcpy(topic, rp->topic, rp->topicSize);
                topic[rp->topicSize] = '\0';
                saved = rp->topic;
                rp->topic = topic;
                (rp->matched->callback)(rp);
                rp->topic = saved;
                if (topic != topicBuf) {
                    rFree(topic);
                }
            } else {
                /*
                    Copy the receive message which is on the stack to an arg block so that it can be passed
                    to the fiber/callback. Allocate the topic here as it is not null terminated in the header
                    incomingMsg will free it.
                 */
                arg = rAllocType(MqttRecv);
                memcpy(arg, rp, sizeof(MqttRecv));
                //  Delivery runs after mq->buf may have been compacted or grown: keep no pointers into it
                arg->start = 0;
                arg->codes = 0;
                arg->numCodes = 0;
                arg->matched = 0;
                arg->topic = rAlloc(rp->topicSize + 1);
                sncopy(arg->topic, rp->topicSize + 1, (char*) rp->topic, rp->topicSize);
                if (rp->dataSize > 0) {
                    if ((arg->data = rAlloc(rp->dataSize + 1)) == 0) {
                        rFree(arg->topic);
                        rFree(arg);
                        break;
                    }
                    memcpy(arg->data, rp->data, rp->dataSize);
                    arg->data[arg->dataSize] = 0;
                } else {
                    arg->data = 0;
                }
                /*
                    Deliver via the event queue, which allocates a fiber when one is free. Allocating
                    here would exhaust the fiber pool on a burst of packets.
                 */
                mq->fiberCount++;
                mq->deliveries++;
                hold(mq);
                rStartEvent((REventProc) incomingMsg, arg, 0);
            }
        }
        break;

    case MQTT_PACKET_PUB_ACK:
        msg = findSent(mq, MQTT_PACKET_PUBLISH, rp->id);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Ack received for unknown pubAck");
            break;
        } else {
            wait = msg->wait;
            fiber = msg->fiber;
            setState(mq, msg, MQTT_COMPLETE);
            if (wait & MQTT_WAIT_ACK) {
                rResumeFiber(fiber, 0);
            }
        }
        break;

    case MQTT_PACKET_PUB_REC:
        // check if this is a duplicate
        if (findMsg(mq, MQTT_PACKET_PUB_REL, rp->id) != NULL) {
            break;
        }
        msg = findSent(mq, MQTT_PACKET_PUBLISH, rp->id);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Unknown ack for pubRec message");
            break;
        }
        rc = pubRel(mq, msg);
        if (rc != 0) {
            setError(mq, rc, "Cannot send rel for message");
            break;
        }
        //  The PUBREL now carries the waiter, so the publish message has no waiter of its own
        msg->wait = 0;
        setState(mq, msg, MQTT_COMPLETE);
        break;

    case MQTT_PACKET_PUB_REL:
        msg = findMsg(mq, MQTT_PACKET_PUB_REC, rp->id);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Unknown ack for pubRel message");
            break;
        }
        setState(mq, msg, MQTT_COMPLETE);
        rc = pubComp(mq, rp->id);
        if (rc != 0) {
            setError(mq, rc, "Cannot send pubRel message");
            break;
        }
        break;

    case MQTT_PACKET_PUB_COMP:
        msg = findSent(mq, MQTT_PACKET_PUB_REL, rp->id);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Unknown ack for pubComp message");
            break;
        }
        wait = msg->wait;
        fiber = msg->fiber;
        //  The waiter frees its publish message. The PUBREL is freed when dequeued.
        msg->wait = 0;
        setState(mq, msg, MQTT_COMPLETE);
        if (wait & MQTT_WAIT_ACK) {
            rResumeFiber(fiber, 0);
        }
        break;

    case MQTT_PACKET_SUB_ACK:
        msg = findSent(mq, MQTT_PACKET_SUB, rp->id);
        if (msg == NULL) {
            setError(mq, R_ERR_BAD_ACK, "Unknown ack for subAck message");
            break;
        }
        wait = msg->wait;
        fiber = msg->fiber;

        setState(mq, msg, MQTT_COMPLETE);
        /*
            A refused subscription is an outcome for the caller, not a connection failure.
            One topic per SUBSCRIBE, so one return code.
         */
        result = 0;
        if (rp->codes[0] == MQTT_SUBACK_FAILURE) {
            rError("mqtt", "Broker refused subscription");
            result = R_ERR_CANT_COMPLETE;
        }
        if (wait & MQTT_WAIT_ACK) {
            rResumeFiber(fiber, (void*) (ssize) result);
        }
        break;

    case MQTT_PACKET_UNSUB_ACK:
        msg = findSent(mq, MQTT_PACKET_UNSUB, rp->id);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Unknown ack for unsubAck message");
        } else {
            wait = msg->wait;
            fiber = msg->fiber;
            setState(mq, msg, MQTT_COMPLETE);
            if (wait & MQTT_WAIT_ACK) {
                rResumeFiber(fiber, 0);
            }
        }
        break;

    case MQTT_PACKET_PING_ACK:
        msg = findSent(mq, MQTT_PACKET_PING, -1);
        if (msg == NULL) {
            rc = setError(mq, R_ERR_BAD_ACK, "Unknown ack for pingResp message");
        } else {
            wait = msg->wait;
            fiber = msg->fiber;
            setState(mq, msg, MQTT_COMPLETE);
            if (wait & MQTT_WAIT_ACK) {
                rResumeFiber(fiber, 0);
            }
        }
        break;

    default:
        rc = setError(mq, R_ERR_BAD_RESPONSE, "Bad response message");
        break;
    }
    return rc;
}

/*
    This is run via its own fiber
 */
static void incomingMsg(MqttRecv *rp)
{
    Mqtt   *mq;
    RFiber *fiber;

    if (!rp || !rp->mq) {
        return;
    }
    mq = rp->mq;

    /*
        Do not deliver to a client freed by application code. Resolve the subscription again: the one
        matched on receipt may have been unsubscribed and freed while this delivery was queued.
     */
    if (!mq->freeing && (rp->matched = getTopic(mq, rp)) != 0 && rp->matched->callback) {
        (rp->matched->callback)(rp);
    }
    //  This was allocated in processRecvMsg
    rFree(rp->topic);
    rFree(rp->data);
    rFree(rp);
    mq->fiberCount--;
    mq->deliveries--;
    if (mq->receiver && (mq->deliveries <= MQTT_MAX_DELIVERIES / 2 || mq->freeing)) {
        fiber = mq->receiver;
        mq->receiver = 0;
        rResumeFiber(fiber, 0);
    }
    release(mq);
}

static MqttTopic *allocTopic(Mqtt *mq, MqttCallback callback, cchar *topic, MqttWaitFlags wait)
{
    MqttTopic *tp;

    if (!mq || !topic || !callback) {
        return NULL;
    }
    if (slen(topic) > MQTT_MAX_TOPIC_SIZE) {
        rTrace("mqtt", "Topic is too big");
        return NULL;
    }
    tp = rAllocType(MqttTopic);
    tp->topic = sclone(topic);
    tp->segments = splitTopic(topic, slen(topic), &tp->segbuf);
    tp->callback = callback;
    tp->wait = wait;
    return tp;
}

/*
    Free the local subscriptions matching the topic, or all of them if topic is NULL. With a
    master prefix, also free the subscriptions that lie under it.
 */
static void freeTopics(Mqtt *mq, cchar *topic, cchar *prefix)
{
    MqttTopic *tp;
    int       i;

    if (!mq) {
        return;
    }
    for (i = rGetListLength(mq->topics) - 1; i >= 0; i--) {
        tp = rGetItem(mq->topics, i);
        if (!topic || smatch(topic, tp->topic) || (prefix && underMaster(tp->topic, prefix))) {
            freeTopic(tp);
            rRemoveItemAt(mq->topics, i);
        }
    }
}

static void freeTopic(MqttTopic *tp)
{
    if (!tp) {
        return;
    }
    rFree(tp->topic);
    rFree(tp->segments);
    rFree(tp->segbuf);
    rFree(tp);
}

#if KEEP
static void showTopics(Mqtt *mq)
{
    MqttTopic *tp;
    int       next;

    for (ITERATE_ITEMS(mq->topics, tp, next)) {
        printf("TOPIC %s\n", tp->topic);
        printf("  SEG %s\n", tp->segments[0]);
    }
}
#endif

static MqttTopic *getTopic(Mqtt *mq, MqttRecv *rp)
{
    MqttTopic *tp;
    cchar     **segments;
    char      *segbuf;
    int       next;

    if (!mq || !rp) {
        return NULL;
    }
    if ((segments = splitTopic(rp->topic, rp->topicSize, &segbuf)) == 0) {
        return 0;
    }
    for (ITERATE_ITEMS(mq->topics, tp, next)) {
        if (matchTopic(tp, segments)) {
            rFree(segbuf);
            rFree(segments);
            return tp;
        }
    }
    rFree(segbuf);
    rFree(segments);
    return 0;
}

static cchar **splitTopic(cchar *topic, size_t topicLen, char **segbuf)
{
    cchar  *cp;
    char   *next, **segments;
    size_t count;
    int    i;

    if (!topic || !segbuf) {
        return NULL;
    }
    for (count = 1, cp = topic; cp < &topic[topicLen]; cp++) {
        if (*cp == '/') count++;
    }
    segments = rAlloc((count + 1) * sizeof(char*));
    *segbuf = rAlloc(topicLen + 1);
    memcpy(*segbuf, topic, topicLen);
    (*segbuf)[topicLen] = '\0';

    // Every "/" separates a level and empty levels are significant: "a//b", "/a/b" and "a/b/" differ from "a/b"
    for (i = 0, next = *segbuf; next; i++) {
        segments[i] = next;
        if ((next = strchr(next, '/')) != 0) {
            *next++ = '\0';
        }
    }
    segments[i] = 0;
    return (cchar**) segments;
}

static bool matchTopic(MqttTopic *tp, cchar **segments)
{
    cchar **ip, **mp;

    if (!tp || !segments) {
        return 0;
    }
    for (mp = tp->segments, ip = segments; *mp && *ip; mp++, ip++) {
        if ((*mp)[0] == '#') {
            // Multi-level wildcard (must be last term)
            return *(mp + 1) == NULL;
        }
        if ((*mp)[0] == '+') {
            // Single-level wildcard (can be in the middle)
            continue;
        }
        if (!smatch(*mp, *ip)) {
            return 0;
        }
    }
    if (*ip == NULL && *mp != NULL) {
        // Topic is exhausted, filter is not. Match only if filter has '#' left.
        return (*mp)[0] == '#' && *(mp + 1) == NULL;
    }
    return *mp == NULL && *ip == NULL;
}

static int checkHdr(Mqtt *mq, MqttHdr *hdr)
{
    uchar flags, type, requiredFlags, requiredFlagsMask;

    if (!mq || !hdr) {
        return R_ERR_BAD_ARGS;
    }
    // get value and rules
    type = hdr->type;
    flags = hdr->flags;
    requiredFlags = MqttHdr_rules.requiredFlags[type];
    requiredFlagsMask = MqttHdr_rules.requiredFlagsMask[type];

    // check for valid type
    if (!MqttHdr_rules.typeIsValid[type]) {
        return setError(mq, R_ERR_BAD_DATA, "Invalid type in header");
    }
    // check that flags are appropriate
    if (MQTT_BITFIELD_RULE_VIOLOATION(flags, requiredFlags, requiredFlagsMask)) {
        return setError(mq, R_ERR_BAD_STATE, "Invalid flags");
    }
    return 0;
}

static int unpackRespHdr(Mqtt *mq, MqttRecv *rp)
{
    MqttHdr *hdr;
    RBuf    *buf;
    cuchar  *bp, *end, *start;
    uchar   c;
    uint32  lvalue;
    int     err, shift;

    if (!mq || !rp || rGetBufLength(mq->buf) <= 0) {
        return R_ERR_BAD_ARGS;
    }
    buf = mq->buf;
    bp = start = (cuchar*) rGetBufStart(buf);
    end = (cuchar*) rGetBufEnd(buf);

    hdr = &(rp->hdr);
    hdr->length = 0;
    hdr->type = *bp >> 4;
    hdr->flags = *bp++ & 0x0F;

    shift = 0;
    do {
        if (shift >= 28) {
            return setError(mq, R_ERR_BAD_RESPONSE, "Cannot unpack response header");
        }
        if (bp >= end) {
            //  end of input
            return 0;
        }
        c = (uchar) * bp++;
        lvalue = (uint32) ((c & 0x7F) << shift);
        if (hdr->length > MAXUINT - lvalue) {
            return setError(mq, R_ERR_BAD_RESPONSE, "Message length overflow");
        }
        hdr->length += lvalue;
        shift += 7;
    } while (c & 0x80);

    if ((err = checkHdr(mq, hdr)) != 0) {
        return err;
    }
    if (hdr->length > mq->maxMessage) {
        return setError(mq, R_ERR_BAD_RESPONSE, "Message length %d too big", hdr->length);
    }
    if (&bp[hdr->length] > end) {
        //  Have not read all remaining input
        return 0;
    }
    return (int) (bp - start);
}

static int packHdr(Mqtt *mq, uchar *start, MqttHdr *hdr)
{
    uchar  *bp;
    int    err;
    uint32 length;

    if (!hdr || !start) {
        return R_ERR_BAD_NULL;
    }
    err = checkHdr(mq, hdr);
    if (err) {
        return err;
    }
    bp = start;
    *bp =  (((uchar) hdr->type) << 4) & 0xF0;
    *bp++ |= ((uchar) hdr->flags) & 0x0F;

    /*
        Length is the size of the remaining portion of the message after encoding the fixed header and packet length
     */
    if (hdr->length >= mq->maxMessage) {
        return setError(mq, R_ERR_WONT_FIT, "Message too big");
    }
    length = hdr->length;
    do {
        *bp++ = length & 0x7F;
        if (length > 127) {
            bp[-1] |= 0x80;
        }
        length = length >> 7;
    } while (length > 0);

    return (int) (bp - start);
}

static MqttMsg *allocMsg(Mqtt *mq, uint type, int id, size_t size)
{
    MqttMsg *msg;

    (void) mq;

    // Reject negative and oversized sizes before adding header slack
    if (size < 0) {
        return NULL;
    }
    if (size > (ssize) (MAXUINT - 7)) {
        // Message too big (would overflow when adding header slack)
        return NULL;
    }
    if ((msg = rAllocType(MqttMsg)) == NULL) {
        return NULL;
    }
    //  Fixed header is 5 bytes. So reserve 7 bytes for safety
    size += 7;
    if (size <= MQTT_INLINE_BUF_SIZE) {
        msg->buf = msg->inlineBuf;
    } else {
        msg->buf = rAlloc(size);
    }
    msg->end = msg->start = msg->buf;
    msg->endbuf = &msg->buf[size];
    msg->type = (MqttPacketType) type;
    msg->id = id;
    msg->state = MQTT_UNSENT;
    return msg;
}

static void freeMsg(MqttMsg *msg)
{
    if (msg && !msg->hold) {
        if (msg->buf != msg->inlineBuf) {
            rFree(msg->buf);
        }
        rFree(msg);
    }
}

static int unpackConn(Mqtt *mq, MqttRecv *rp, cuchar *bp)
{
    if (rp->hdr.length != 2) {
        return setError(mq, R_ERR_BAD_VALUE, "Bad header length");
    }
    if (*bp & 0xFE) {
        // only bit 1 can be set
        return setError(mq, R_ERR_BAD_VALUE, "Bad conn ack value");
    } else {
        rp->hasSession = *bp++;
    }
    if (*bp > 5) {
        // only bit 1 can be set
        return setError(mq, R_ERR_BAD_VALUE, "Bad conn ack value");
    } else {
        rp->code = (MqttConnCode) * bp++;
    }
    return (int) (bp - rp->start);
}

/*
    Receive and unpack a publish message
 */
static int unpackPublish(Mqtt *mq, MqttRecv *rp, cuchar *bp)
{
    MqttHdr *hdr;
    size_t  topicSize;

    hdr = &(rp->hdr);

    rp->dup = (hdr->flags & MQTT_DUP) >> 3;
    rp->qos = (hdr->flags & MQTT_QOS_FLAGS_MASK) >> 1;
    rp->retain = hdr->flags & MQTT_RETAIN;

    if (rp->qos > 2) {
        return setError(mq, R_ERR_BAD_RESPONSE, "Bad QoS in received message");
    }
    //  Topic length and at least one topic byte. The payload may be empty (MQTT 3.1.1 3.3.3).
    if (rp->hdr.length < 3) {
        return setError(mq, R_ERR_BAD_RESPONSE, "Bad received message length");
    }
    topicSize = unpackUint16(bp);
    bp += 2;
    if (topicSize > hdr->length - 2) {
        return setError(mq, R_ERR_BAD_RESPONSE, "Topic size exceeds buffer");
    }
    // A topic name is non-empty and holds no wildcard or NUL
    if (topicSize == 0 || memchr(bp, '\0', topicSize) || memchr(bp, '+', topicSize) || memchr(bp, '#', topicSize)) {
        return setError(mq, R_ERR_BAD_RESPONSE, "Invalid topic name in received message");
    }
    rp->topic = (char*) bp;
    rp->topicSize = topicSize;
    bp += topicSize;

    if (rp->qos > 0) {
        if ((bp + 2) > (rp->start + rp->hdr.length)) {
            return setError(mq, R_ERR_BAD_RESPONSE, "Bad received message length for packet ID");
        }
        rp->id = unpackUint16(bp);
        bp += 2;
    }
    rp->data = (char*) bp;
    if (rp->qos == 0) {
        rp->dataSize = hdr->length - topicSize - 2;
    } else {
        rp->dataSize = hdr->length - topicSize - 4;
    }
    if (rp->dataSize < 0) {
        return setError(mq, R_ERR_BAD_RESPONSE, "Bad received message length");
    }
    bp += rp->dataSize;
    return (int) (bp - rp->start);
}

static MqttMsg *packPub(Mqtt *mq, MqttPacketType type, int id)
{
    MqttHdr hdr;
    MqttMsg *msg;
    uchar   *bp;
    size_t  length;
    int     rc;

    hdr.type = type;
    hdr.flags = (type == MQTT_PACKET_PUB_REL) ? 0x02 : 0;

    /*
        Variable portion: ID
     */
    length = 2;
    hdr.length = (uint) length;

    if ((msg = allocMsg(mq, type, id, length)) == 0) {
        return 0;
    }
    bp = msg->start;

    rc = packHdr(mq, bp, &hdr);
    if (rc < 0) {
        freeMsg(msg);
        return 0;
    }
    bp += rc;
    bp += packUnit16(bp, id);
    msg->end = bp;

    return msg;
}

static int unpackPub(Mqtt *mq, MqttRecv *rp, cuchar *bp)
{
    uint16 id;

    (void) mq;

    if (rp->hdr.length != 2) {
        return R_ERR_BAD_RESPONSE;
    }
    id = unpackUint16(bp);
    bp += 2;
    rp->id = id;
    return (int) (bp - rp->start);
}

static int unpackSuback(Mqtt *mq, MqttRecv *rp, cuchar *bp)
{
    uint length;

    (void) mq;

    if (rp->hdr.length < 3) {
        return R_ERR_BAD_RESPONSE;
    }
    rp->id = unpackUint16(bp);
    bp += 2;
    length = rp->hdr.length - 2;

    rp->numCodes = (int) length;
    rp->codes = bp;
    bp += length;
    return (int) (bp - rp->start);
}

static int unpackUnsubAck(Mqtt *mq, MqttRecv *rp, cuchar *bp)
{
    (void) mq;

    if (rp->hdr.length != 2) {
        return R_ERR_BAD_RESPONSE;
    }
    rp->id = unpackUint16(bp);
    bp += 2;
    return (int) (bp - rp->start);
}

static int unpackResp(Mqtt *mq, MqttRecv *rp)
{
    cuchar *bp, *start;
    int    rc;

    memset(rp, 0, sizeof(MqttRecv));
    start = (cuchar*) rGetBufStart(mq->buf);

    if ((rc = unpackRespHdr(mq, rp)) <= 0) {
        return rc;
    }
    bp = &start[rc];
    rp->start = bp;

    switch (rp->hdr.type) {
    case MQTT_PACKET_CONN_ACK:
        rc = unpackConn(mq, rp, bp);
        break;
    case MQTT_PACKET_PUBLISH:
        rc = unpackPublish(mq, rp, bp);
        break;
    case MQTT_PACKET_PUB_ACK:
        rc = unpackPub(mq, rp, bp);
        break;
    case MQTT_PACKET_PUB_REC:
        rc = unpackPub(mq, rp, bp);
        break;
    case MQTT_PACKET_PUB_REL:
        rc = unpackPub(mq, rp, bp);
        break;
    case MQTT_PACKET_PUB_COMP:
        rc = unpackPub(mq, rp, bp);
        break;
    case MQTT_PACKET_SUB_ACK:
        rc = unpackSuback(mq, rp, bp);
        break;
    case MQTT_PACKET_UNSUB_ACK:
        rc = unpackUnsubAck(mq, rp, bp);
        break;
    case MQTT_PACKET_PING_ACK:
        //  MQTT 3.1.1 3.13.1: PINGRESP has no variable header and no payload
        if (rp->hdr.length != 0) {
            return setError(mq, R_ERR_BAD_RESPONSE, "Bad ping response length");
        }
        return rc;
    default:
        return setError(mq, R_ERR_BAD_RESPONSE, "Bad response");
    }
    if (rc < 0) {
        return rc;
    }
    bp += rc;
    return (int) (bp - start);
}

static int packUnit16(uchar *bp, uint16 integer)
{
    uint16 integer_htons = MQTT_HTONS(integer);

    memcpy(bp, &integer_htons, 2);
    return 2;
}

static uint16 unpackUint16(cuchar *bp)
{
    uint16 integer_htons;

    memcpy(&integer_htons, bp, 2);
    return MQTT_NTOHS(integer_htons);
}

static int packString(uchar *bp, cchar *str)
{
    int i, length;

    length = (int) slen(str);
    if (length > 0xFFFF) {
        return -1;
    }
    packUnit16(bp, (uint16) length);
    bp += 2;
    for (i = 0; i < length; ++i) {
        *(bp++) = (uchar) str[i];
    }
    return (int) length + 2;
}

#if OLD && 0
/*
    Get the next message ID
    LFSR taps taken from: https://en.wikipedia.org/wiki/Linear-feedback_shift_register
 */
static int getId(Mqtt *mq)
{
    MqttMsg *msg;
    uint    lsb;
    int     exist = 0;
    int     retries = 65536;

    if (mq->nextId == 0) {
        mq->nextId = 163;
    }
    do {
        lsb = mq->nextId & 1;
        (mq->nextId) >>= 1;
        if (lsb) {
            // SECURITY Acceptable: - this is a LFSR sequence and message won't live long enough to wrap IDs
            mq->nextId ^= 0xB400u;
        }
        // check that the ID is unique
        exist = 0;
        for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
            if (msg->id == mq->nextId) {
                exist = 1;
                break;
            }
        }
        if (--retries < 0) {
            setError(mq, R_ERR_CANT_COMPLETE, "Cannot allocate unique message ID");
            return -1;
        }
    } while (exist);
    return mq->nextId;
}
#else
static int getId(Mqtt *mq)
{
    uint16  id;
    MqttMsg *msg;
    int     tries;

    /*  Initialise the counter on first use or after wrap  */
    if (mq->nextId == 0 || mq->nextId > 0xFFFF) {
        mq->nextId = 1;                 /* 0 is forbidden by the spec */
    }
    /*
        Search for a free identifier.
        We will make at most 65535 attempts – guaranteed to terminate
        because the queue cannot hold more than that many in-flight msgs.
     */
    for (tries = 0; tries < 0xFFFF; tries++) {
        id = mq->nextId++;

        //  Wrap around and skip 0 (invalid)
        if (mq->nextId > 0xFFFF) {
            mq->nextId = 1;
        }
        if (id == 0) {
            continue;
        }
        //  Check if this id is already in use
        bool inUse = 0;
        for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
            if (msg->id == id) {
                inUse = 1;
                break;
            }
        }
        if (!inUse) {
            return (int) id;
        }
    }
    //  All ids are in use – treat as fatal protocol error
    setError(mq, R_ERR_CANT_COMPLETE, "Cannot allocate unique MQTT message-id");
    return -1;
}
#endif

PUBLIC bool mqttCheckQueue(Mqtt *mq)
{
    MqttMsg *msg;

    if (!mq) {
        return 0;
    }
    for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
        if (!msg->next || !msg->prev) {
            return 0;
        }
    }
    return 1;
}

static void queueMsg(Mqtt *mq, MqttMsg *msg, uchar *end)
{
    msg->next = &mq->head;
    msg->prev = mq->head.prev;
    mq->head.prev->next = msg;
    mq->head.prev = msg;

    //  Convenience to set the end of message data
    if (end) {
        msg->end = end;
    }
    if (mq->sock && mq->sock->wait) {
        rSetWaitMask(mq->sock->wait, R_IO, rGetTicks() + MQTT_WAIT_TIMEOUT);
    }
}

static void dequeueMsg(Mqtt *mq, MqttMsg *msg)
{
    (void) mq;

    msg->prev->next = msg->next;
    msg->next->prev = msg->prev;
    msg->next = NULL;
    msg->prev = NULL;
    if (!(msg->wait & (MQTT_WAIT_SENT | MQTT_WAIT_ACK))) {
        freeMsg(msg);
    }
}

PUBLIC int mqttMsgsToSend(Mqtt *mq)
{
    MqttMsg *msg;
    Ticks   now;
    int     count;

    if (!mq) {
        return 0;
    }
    now = rGetTicks();
    count = 0;
    for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
        if (msg->state == MQTT_UNSENT ||
            (msg->state == MQTT_AWAITING_ACK && (now > (msg->sent + mq->msgTimeout)))) {
            count++;
        }
    }
    return count;
}

PUBLIC int mqttGetQueueCount(Mqtt *mq)
{
    MqttMsg *msg;
    int     count;

    if (!mq) {
        return 0;
    }
    for (count = 0, msg = mq->head.next; msg != &mq->head; msg = msg->next) {
        count++;
    }
    return count;
}

static MqttMsg *findMsg(Mqtt *mq, MqttPacketType type, int id)
{
    MqttMsg *msg;

    if (!mq) {
        return NULL;
    }
    for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
        if (msg->type == type) {
            if (id == msg->id) {
                return msg;
            }
        }
    }
    return 0;
}

/*
    Find a message that has been fully sent and awaits its acknowledgement. An id of -1 matches any.
 */
static MqttMsg *findSent(Mqtt *mq, MqttPacketType type, int id)
{
    MqttMsg *msg;

    if (!mq) {
        return NULL;
    }
    for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
        if (msg->type == type && msg->state == MQTT_AWAITING_ACK && (id < 0 || id == msg->id)) {
            return msg;
        }
    }
    return 0;
}

static int countMsgs(Mqtt *mq, MqttPacketType type)
{
    MqttMsg *msg;
    int     count;

    count = 0;
    for (msg = mq->head.next; msg != &mq->head; msg = msg->next) {
        if (msg->type == type) {
            count++;
        }
    }
    return count;
}

PUBLIC int mqttSetWill(Mqtt *mq, cchar *topic, cvoid *msg, size_t size)
{
    if (!mq || !topic || !msg || size <= 0) {
        return R_ERR_BAD_ARGS;
    }
    if (slen(topic) > MQTT_MAX_TOPIC_SIZE) {
        return R_ERR_BAD_ARGS;
    }
    //  The will message is carried in the CONNECT packet with a two byte length
    if (size > 0xFFFF) {
        return R_ERR_BAD_ARGS;
    }
    rFree(mq->willTopic);
    rFree(mq->willMsg);
    mq->willTopic = sclone(topic);
    mq->willMsg = rAlloc(size);
    memcpy(mq->willMsg, msg, size);
    mq->willMsgSize = size;
    return 0;
}

static void setState(Mqtt *mq, MqttMsg *msg, int state)
{
    if (!mq || !msg) {
        return;
    }
    msg->state = (MqttMsgState) state;
    if (msg->state == MQTT_COMPLETE) {
        dequeueMsg(mq, msg);
    }
}

/*
    Set an error condition. Only used for errors that are fatal to the connection.
    User should reconnect when a network close event is detected as a result.
 */
static int setError(Mqtt *mq, int error, cchar *fmt, ...)
{
    va_list ap;
    char    *msg;

    va_start(ap, fmt);
    msg = sfmtv(fmt, ap);
    va_end(ap);

    mq->error = error;
    if (error != R_ERR_NETWORK) {
        rTrace("mqtt", "Mqtt error %d: %s. Closing socket.", error, msg);
    }
    if (mq->errorMsg) {
        //  Keep the first message: it names the root cause and the later ones are consequences
        rFree(msg);
    } else {
        mq->errorMsg = msg;
    }
    if (mq->sock) {
        rDisconnectSocket(mq->sock);
    }
    return error;
}

PUBLIC bool mqttIsConnected(Mqtt *mq)
{
    if (!mq || !mq->connected || mq->error) {
        return 0;
    }
    if (rIsSocketClosed(mq->sock)) {
        return 0;
    }
    return 1;
}

PUBLIC cchar *mqttGetError(Mqtt *mq)
{
    if (!mq) {
        return NULL;
    }
    /*
        The recorded message names the root cause. Fall back to the error code for an error set
        without one, such as the code that marks the instance dead during teardown.
     */
    if (mq->errorMsg) {
        return mq->errorMsg;
    }
    return mq->error ? rGetError(mq->error) : "";
}

static int getStringLen(cchar *s)
{
    int len;

    if (!s) {
        return -1;
    }
    len = (int) slen(s);
    if (len > 0xFFFF) {
        return -1;
    }
    return 2 + len;
}

/*
    AWS supports a smaller 128K max message size
 */
PUBLIC void mqttSetMessageSize(Mqtt *mq, size_t size)
{
    if (!mq || size <= 0) {
        return;
    }
    mq->maxMessage = size;
}

PUBLIC void mqttSetMaxQueue(Mqtt *mq, int count)
{
    if (!mq || count <= 0) {
        return;
    }
    mq->maxQueue = count;
}

PUBLIC void mqttSetKeepAlive(Mqtt *mq, Ticks keepAlive)
{
    if (!mq) {
        return;
    }
    if (keepAlive <= 0) {
        keepAlive = MQTT_KEEP_ALIVE;
    }
    if (keepAlive >= MAXINT64) {
        keepAlive /= 2;
    }
    mq->keepAlive = keepAlive;
}

PUBLIC void mqttSetTimeout(Mqtt *mq, Ticks timeout)
{
    if (!mq) {
        return;
    }
    if (timeout < 0) {
        timeout = MQTT_TIMEOUT;
    } else if (timeout == 0) {
        timeout = MAXINT64;
    }
    if (timeout >= MAXINT64) {
        //  To prevent integer overflows when doing simple date math
        timeout /= 10;
    }
    mq->timeout = timeout;
}

PUBLIC Time mqttGetLastActivity(Mqtt *mq)
{
    if (!mq) {
        return 0;
    }
    return mq->lastActivity;
}

/*
    Validate a topic string for publishing or subscribing
    We don't validate the full UTF-8 correctness, just the basic rules
 */
static bool validateTopic(cchar *topic, bool publish)
{
    size_t i, len;

    len = slen(topic);
    if (len < 0 || len > MQTT_MAX_TOPIC_SIZE || topic == NULL || *topic == '\0') {
        return 0;
    }
    for (i = 0; i < len; i++) {
        uchar c = (uchar) topic[i];
        if (c == '\0') {
            // Null character not allowed
            return 0;
        }
        //  Optionally, you might reject other control characters (below 0x20) except tab/newline etc.
        if (c < 0x20 || c == 0x7F) {
            // control characters generally undesirable
            return 0;
        }
        if (publish) {
            if (c == '+' || c == '#') {
                // Wildcards not allowed in topic names when publishing
                return 0;
            }
        } else {
            if (c == '#') {
                // '#' must be last character, and either the only one in its level, i.e. preceded by '/' or at start
                if (i != len - 1) {
                    // # not at end
                    return 0;
                }
                if (i > 0 && topic[i - 1] != '/') {
                    // not preceded by /
                    return 0;
                }
            } else if (c == '+') {
                /*/
                 + must occupy full level: i.e. either at start or preceded by /, and either at end or followed by /
                 */
                if (i > 0 && topic[i - 1] != '/') {
                    return 0;
                }
                if (i + 1 < len && topic[i + 1] != '/') {
                    return 0;
                }
            }
        }
    }
    return 1;
}

#else
PUBLIC void dummyMqtt(void)
{
}
#endif /* ME_COM_MQTT */

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */

#else
void dummyMqtt(){}
#endif /* ME_COM_MQTT */

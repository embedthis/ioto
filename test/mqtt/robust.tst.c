/*
    robust.tst.c - Resilience under load and during teardown, against the scripted broker

    These cover the ways a hostile or merely fast broker can drive the client off its happy path:
    a delivery burst larger than the fiber pool, a partial packet left in the socket, a teardown
    that races a queued resume, and the error paths that must not lose the root cause.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "fakebroker.h"

/*********************************** Defines **********************************/

#define BURST_PACKETS   400                 /* PUBLISH packets sent in one write */
#define BURST_FIBERS    24                  /* Fiber ceiling, well under the burst */

/*********************************** Locals ***********************************/

static FakeBroker *fb;
static int        events[8];
static int        received;
static Mqtt       *shared;
static RSocket    *sharedSock;
static int        publishes;
static Ticks      sleepElapsed;
static int        waiterFreeing;
static int        waiterError;
static int        waiterRefused;
static int        peakBacklog;
static int        entered, left;

/************************************ Code ************************************/

static void eventProc(Mqtt *mq, int event)
{
    if (event > 0 && event < 8) {
        events[event]++;
    }
}

static void onMessage(const MqttRecv *rp)
{
    received++;
}

static void onUnsubscribe(const MqttRecv *rp)
{
    received++;
    mqttUnsubscribe(rp->mq, "reply/once", 0);
}

static void onSlow(const MqttRecv *rp)
{
    if (rp->mq->fiberCount > peakBacklog) {
        peakBacklog = rp->mq->fiberCount;
    }
    entered = 1;
    rSleep(5);
    received++;
    left = 1;
}

static void resetState(void)
{
    memset(events, 0, sizeof(events));
    received = 0;
    publishes = 0;
    sleepElapsed = 0;
    waiterFreeing = waiterError = waiterRefused = 0;
    peakBacklog = entered = left = 0;
    fbClearPackets(fb);
}

static Mqtt *openClient(cchar *id, RSocket **sockp)
{
    Mqtt    *mq;
    RSocket *sock;

    resetState();
    sock = fbConnect(fb);
    ttrue(sock);
    mq = mqttAlloc(id, eventProc);
    ttrue(mq);
    tcall(mqttConnect(mq, sock, 0, MQTT_WAIT_ACK), 0);
    *sockp = sock;
    return mq;
}

static void closeClient(Mqtt *mq, RSocket *sock)
{
    mqttFree(mq);
    rFreeSocket(sock);
    WAIT_UNTIL(!fb->running, 2000);
}

/*
    Send count QoS 0 PUBLISH packets carrying a payload of dataSize bytes, in a single write
 */
static void sendBurst(cchar *topic, int count, size_t dataSize)
{
    uchar  *buf, *bp, *data;
    size_t size;
    int    i;

    data = rAlloc(dataSize);
    memset(data, 'x', dataSize);
    size = fbPublishSize(topic, dataSize);
    buf = rAlloc(size * (size_t) count);
    bp = buf;
    for (i = 0; i < count; i++) {
        bp += fbBuildPublish(bp, topic, data, dataSize, 0, 0, 0);
    }
    fbSend(fb, buf, (size_t) (bp - buf));
    rFree(buf);
    rFree(data);
}

/*
    A delivery burst larger than the fiber pool must be paced, not dropped, and must never resume
    the receiving fiber. Delivery is deferred through the event queue, which allocates the fiber
    when it runs the event and re-queues until one is free.
 */
static void testDeliveryBurst(void)
{
    RSocket *sock;
    Mqtt    *mq;
    int     maxFibers, poolMin, poolMax;

    rGetFiberStats(NULL, &maxFibers, NULL, &poolMax, &poolMin, NULL, NULL);
    rSetFiberLimits(BURST_FIBERS, poolMin, 4);

    mq = openClient("robust-burst", &sock);
    tcall(mqttSubscribe(mq, onMessage, 0, MQTT_WAIT_ACK, "e/#"), 0);

    sendBurst("e/x", BURST_PACKETS, 2);

    //  Every message is delivered, however small the pool
    WAIT_UNTIL(received >= BURST_PACKETS, 20000);
    teq(received, BURST_PACKETS);

    //  No dropped message leaks its hold or its fiber count, so the client can still be freed
    WAIT_UNTIL(mq->fiberCount == 0, 5000);
    teq(mq->fiberCount, 0);
    teq((int) mq->holds, 0);
    teq(mq->error, 0);
    ttrue(mqttIsConnected(mq));

    closeClient(mq, sock);
    rSetFiberLimits(maxFibers, poolMin, poolMax);
}

/*
    The receive buffer must not grow once per packet. Parsing what is already buffered before
    reading again keeps a stream of small packets inside a bounded buffer.
 */
static void testReceiveBufferBounded(void)
{
    RSocket *sock;
    Mqtt    *mq;
    size_t  size;

    mq = openClient("robust-bufsize", &sock);
    tcall(mqttSubscribe(mq, onMessage, 0, MQTT_WAIT_ACK, "b/#"), 0);

    //  Far more bytes in flight than the bound below, so growing once per packet would exceed it
    sendBurst("b/x", BURST_PACKETS, 64);
    WAIT_UNTIL(received >= BURST_PACKETS, 20000);
    teq(received, BURST_PACKETS);

    //  rGrowBuf never shrinks the buffer, so the final size is the peak
    size = rGetBufSize(mq->buf);
    tinfo("receive buffer grew to %zu bytes", size);
    ttrue(size <= 4 * MQTT_BUF_SIZE);

    closeClient(mq, sock);
}

/*
    A packet split across reads must still be delivered. An edge triggered notifier does not report
    bytes that were already queued, so the receive loop has to read until the socket empties rather
    than wait on a partial packet.
 */
static void testPartialPacketDrain(void)
{
    RSocket *sock;
    Mqtt    *mq;
    char    *data;
    size_t  size;

    mq = openClient("robust-drain", &sock);
    tcall(mqttSubscribe(mq, onMessage, 0, MQTT_WAIT_ACK, "d/#"), 0);

    //  Larger than one read, so the first read leaves a partial packet behind
    size = 3 * MQTT_BUF_SIZE;
    data = rAlloc(size);
    memset(data, 'x', size);
    fbPublish(fb, "d/x", data, size, 0, 0, 0);
    rFree(data);

    WAIT_UNTIL(received >= 1, 3000);
    teq(received, 1);
    teq(mq->error, 0);

    closeClient(mq, sock);
}

static void teardown(void *arg)
{
    mqttFree(shared);
    shared = 0;
}

/*
    Publishes once and then sleeps. A second, spurious resume of this fiber cuts the sleep short.
 */
static void publisher(void *arg)
{
    Ticks start;

    //  Due before the resume that sendMsgs queues, so the teardown runs first
    rStartEvent(teardown, 0, 0);
    mqttPublish(shared, "x", 1, 1, MQTT_WAIT_SENT, "s/x");
    publishes++;

    start = rGetTicks();
    rSleep(200);
    sleepElapsed = rGetTicks() - start;
}

/*
    sendMsgs resumes an MQTT_WAIT_SENT waiter by queueing an event, and a QoS 1 message stays
    queued awaiting its PUBACK. A teardown that runs before that event must not find the waiter
    still attached and queue a second resume of the same fiber.
 */
static void testSingleResumeOnTeardown(void)
{
    resetState();
    fb->ackPublish = 0;
    sharedSock = fbConnect(fb);
    shared = mqttAlloc("robust-resume", eventProc);
    tcall(mqttConnect(shared, sharedSock, 0, MQTT_WAIT_ACK), 0);

    tcall(rSpawnFiber("robust-publisher", publisher, 0), 0);
    WAIT_UNTIL(sleepElapsed > 0, 3000);

    teq(publishes, 1);
    tinfo("publisher slept %lld msec", (int64) sleepElapsed);
    ttrue(sleepElapsed >= 150);

    rFreeSocket(sharedSock);
    sharedSock = 0;
    fbDrop(fb);
    WAIT_UNTIL(!fb->running, 2000);
    fb->ackPublish = 1;
}

/*
    Waits for an acknowledgement that never comes, then checks what it may do once woken by the
    teardown: the client must already be marked dead, a second free must be a no-op and a retry
    must be refused.
 */
static void waiter(void *arg)
{
    waiterError = mqttPublish(shared, "x", 1, 1, MQTT_WAIT_ACK, "w/x");
    waiterFreeing = shared->freeing;

    //  A woken fiber must not be able to re-enter the teardown or re-arm the connection
    mqttFree(shared);
    waiterRefused = mqttConnect(shared, sharedSock, 0, MQTT_WAIT_NONE);
    publishes++;
}

/*
    freeMqtt must mark the client dead before it resumes the fibers waiting on it. A woken fiber
    that frees or retries would otherwise re-enter the teardown on a half freed instance.
 */
static void testFreeMarksDeadBeforeWaking(void)
{
    resetState();
    fb->ackPublish = 0;
    sharedSock = fbConnect(fb);
    shared = mqttAlloc("robust-free", eventProc);
    tcall(mqttConnect(shared, sharedSock, 0, MQTT_WAIT_ACK), 0);

    tcall(rSpawnFiber("robust-waiter", waiter, 0), 0);
    WAIT_UNTIL(mqttGetQueueCount(shared) > 0, 2000);

    mqttFree(shared);
    WAIT_UNTIL(publishes > 0, 3000);

    teq(publishes, 1);
    ttrue(waiterError < 0);
    //  The waiter saw a client already being freed, so its free and its reconnect were refused
    teq(waiterFreeing, 1);
    teq(waiterRefused, R_ERR_BAD_ARGS);

    shared = 0;
    rFreeSocket(sharedSock);
    sharedSock = 0;
    fbDrop(fb);
    WAIT_UNTIL(!fb->running, 2000);
    fb->ackPublish = 1;
}

/*
    Frees the client from inside the receive pass that queued the deferred onConnected event
 */
static void onFastMessage(const MqttRecv *rp)
{
    received++;
    mqttFree(rp->mq);
}

/*
    The deferred onConnected event must be cancelled by the teardown. The broker sends the CONNACK and
    a PUBLISH in one write, so the fast callback frees the client while the event is still pending.
 */
static void testConnectEventCancelled(void)
{
    static uchar connack[] = { 0x20, 0x02, 0x00, 0x00 };
    RSocket      *sock;
    Mqtt         *mq;
    uchar        *buf, *bp;

    resetState();
    fb->ackConnect = 0;
    sock = fbConnect(fb);
    ttrue(sock);
    mq = mqttAlloc("robust-connevent", eventProc);
    ttrue(mq);

    //  Nobody waits for the CONNACK, so onConnected is deferred to the event queue
    tcall(mqttConnect(mq, sock, 0, MQTT_WAIT_NONE), 0);
    tcall(mqttSubscribeMaster(mq, 0, MQTT_WAIT_NONE, "c/#"), 0);
    //  Under the master, so this registers locally without waiting for a SUBACK
    tcall(mqttSubscribe(mq, onFastMessage, 0, MQTT_WAIT_FAST, "c/x"), 0);
    ttrue(fbWait(fb, MQTT_PACKET_CONNECT, 1, 2000));

    //  One write: the CONNACK queues the event, then the PUBLISH frees the client in the same pass
    buf = rAlloc(sizeof(connack) + fbPublishSize("c/x", 2));
    memcpy(buf, connack, sizeof(connack));
    bp = buf + sizeof(connack);
    bp += fbBuildPublish(bp, "c/x", "hi", 2, 0, 0, 0);
    fbSend(fb, buf, (size_t) (bp - buf));
    rFree(buf);

    WAIT_UNTIL(received > 0, 3000);
    teq(received, 1);
    rSleep(100);

    //  Cancelled with the client, so onConnected never ran and never notified
    teq(events[MQTT_EVENT_CONNECTED], 0);

    rFreeSocket(sock);
    fbDrop(fb);
    WAIT_UNTIL(!fb->running, 2000);
    fb->ackConnect = 1;
}

/*
    The tracked event must be cleared once it fires, so that a later teardown has no stale id
 */
static void testConnectEventCleared(void)
{
    RSocket *sock;
    Mqtt    *mq;

    resetState();
    sock = fbConnect(fb);
    mq = mqttAlloc("robust-connfired", eventProc);
    ttrue(mq);

    tcall(mqttConnect(mq, sock, 0, MQTT_WAIT_NONE), 0);
    WAIT_UNTIL(events[MQTT_EVENT_CONNECTED], 2000);
    teq(events[MQTT_EVENT_CONNECTED], 1);
    ttrue(mqttIsConnected(mq));
    teq((int) mq->connectEvent, 0);
    ttrue(mq->keepAliveEvent != 0);

    closeClient(mq, sock);
}

/*
    setError must keep the first message. It names the root cause, and the wrapping call that
    follows it would otherwise both lose it and leak it.
 */
static void testErrorKeepsRootCause(void)
{
    static uchar bad[] = { 0x30, 0x04, 0x00, 0x09, 'a', 'b' };
    RSocket      *sock;
    Mqtt         *mq;

    mq = openClient("robust-error", &sock);
    tcall(mqttSubscribe(mq, onMessage, 0, MQTT_WAIT_ACK, "a"), 0);

    //  A publish whose topic length runs past the packet: unpackPublish fails, then recvMsgs wraps
    fbSend(fb, bad, sizeof(bad));
    WAIT_UNTIL(mq->error, 2000);
    teq(mq->error, R_ERR_BAD_RESPONSE);

    tinfo("error message \"%s\"", mqttGetError(mq));
    tmatch(mqttGetError(mq), "Topic size exceeds buffer");

    closeClient(mq, sock);
}

/*
    A connection that failed on a malformed packet, or dropped mid packet, leaves nothing in the
    receive buffer for the next connection on the same instance to parse
 */
static void reconnectAfter(cchar *id, cuchar *bytes, size_t len, bool drop)
{
    RSocket *sock;
    Mqtt    *mq;

    mq = openClient(id, &sock);
    fbSend(fb, bytes, len);
    if (drop) {
        rSleep(100);
        fbDrop(fb);
    }
    WAIT_UNTIL(mq->error, 2000);
    ttrue(mq->error);
    rFreeSocket(sock);
    fbDrop(fb);

    resetState();
    sock = fbConnect(fb);
    ttrue(sock);
    tcall(mqttConnect(mq, sock, 0, MQTT_WAIT_ACK), 0);
    tcall(mqttSubscribe(mq, onMessage, 1, MQTT_WAIT_ACK, "ok/#"), 0);
    fbPublish(fb, "ok/1", "x", 1, 0, 0, 0);
    WAIT_UNTIL(received == 1, 2000);
    teq(received, 1);
    closeClient(mq, sock);
}

static void testReconnectFlushesBuffer(void)
{
    static uchar bad[] = { 0x30, 0x05, 0x00, 0x02, 'a', '+', 'x' };
    static uchar partial[] = { 0x30, 40, 0x00, 0x02 };

    reconnectAfter("robust-stale-bad", bad, sizeof(bad), 0);
    reconnectAfter("robust-stale-partial", partial, sizeof(partial), 1);
}

/*
    Unsubscribing from a delivery callback while further deliveries for the topic are queued
    must not dispatch them through the freed subscription
 */
static void testUnsubscribeWithQueuedDelivery(void)
{
    RSocket *sock;
    Mqtt    *mq;
    uchar   buf[256];
    size_t  len;

    mq = openClient("robust-unsub-pending", &sock);
    tcall(mqttSubscribe(mq, onUnsubscribe, 0, MQTT_WAIT_ACK, "reply/once"), 0);

    len = fbBuildPublish(buf, "reply/once", "1", 1, 0, 0, 0);
    len += fbBuildPublish(&buf[len], "reply/once", "2", 1, 0, 0, 0);
    fbSend(fb, buf, len);

    WAIT_UNTIL(received >= 1, 2000);
    WAIT_UNTIL(mq->fiberCount == 0, 2000);
    teq(received, 1);
    teq(mq->fiberCount, 0);
    closeClient(mq, sock);
}

/*
    A deferred mqttFree detaches the caller's socket, so the caller may free it at once
 */
static void testDeferredFreeDetachesSocket(void)
{
    RSocket *sock;
    Mqtt    *mq;

    mq = openClient("robust-deferred-free", &sock);
    tcall(mqttSubscribe(mq, onSlow, 1, MQTT_WAIT_ACK, "n/x"), 0);
    fbPublish(fb, "n/x", "1", 1, 0, 0, 0);
    WAIT_UNTIL(entered, 2000);
    ttrue(entered);

    //  The delivery holds the client, so the free is deferred
    mqttDisconnect(mq);
    mqttFree(mq);
    ttrue(mq->sock == NULL);
    rFreeSocket(sock);

    WAIT_UNTIL(left, 2000);
    rSleep(50);
    ttrue(left);
    WAIT_UNTIL(!fb->running, 2000);
}

/*
    A broker that publishes faster than a yielding subscriber consumes is paced by TCP flow
    control: the client stops reading rather than queueing every message
 */
static void testDeliveryBacklogBounded(void)
{
    RSocket *sock;
    Mqtt    *mq;
    int     count;

    count = 4 * MQTT_MAX_DELIVERIES;
    mq = openClient("robust-backlog", &sock);
    tcall(mqttSubscribe(mq, onSlow, 0, MQTT_WAIT_ACK, "b/#"), 0);

    sendBurst("b/x", count, 2);
    WAIT_UNTIL(received >= count, 20000);
    tinfo("peak undelivered %d of %d", peakBacklog, count);
    teq(received, count);
    ttrue(peakBacklog <= MQTT_MAX_DELIVERIES);
    teq(mq->error, 0);
    ttrue(mqttIsConnected(mq));

    //  Receiving resumed: a later message is still delivered
    fbPublish(fb, "b/y", "z", 1, 0, 0, 0);
    WAIT_UNTIL(received == count + 1, 2000);
    teq(received, count + 1);
    closeClient(mq, sock);
}

/*
    A broker that never releases its QoS 2 publishes must not grow the client without bound: the
    connection fails once MQTT_MAX_INFLIGHT are outstanding and local publishes are refused promptly
 */
static void testInboundQos2Bounded(void)
{
    RSocket *sock;
    Mqtt    *mq;
    Ticks   start;
    int     i, rc;

    mq = openClient("robust-qos2", &sock);
    fb->ackPublish = 0;

    for (i = 1; i <= MQTT_MAX_INFLIGHT + 1; i++) {
        fbPublish(fb, "q/x", "z", 1, 2, i, 0);
    }
    WAIT_UNTIL(mq->error != 0, 3000);
    teq(mq->error, R_ERR_TOO_MANY);
    ttrue(mqttGetQueueCount(mq) <= MQTT_MAX_INFLIGHT);

    start = rGetTicks();
    rc = mqttPublish(mq, "x", 1, 1, MQTT_WAIT_NONE, "q/y");
    ttrue(rc < 0);
    ttrue(rGetTicks() - start < 100);

    fb->ackPublish = 1;
    closeClient(mq, sock);
}

/*
    A broker that withholds acknowledgements while the connection stays up must not grow the
    outbound queue without bound: publish is refused with R_ERR_TOO_MANY and the connection survives
 */
static void testOutboundQueueBounded(void)
{
    RSocket *sock;
    Mqtt    *mq;
    int     i, rc, limit;

    limit = 32;
    mq = openClient("robust-queue", &sock);
    mqttSetMaxQueue(mq, limit);
    fb->ackPublish = 0;

    for (i = 0; i < limit + 10; i++) {
        rc = mqttPublish(mq, "x", 1, 1, MQTT_WAIT_NONE, "o/x");
        if (i < limit) {
            teq(rc, 0);
        } else {
            teq(rc, R_ERR_TOO_MANY);
        }
    }
    ttrue(mqttGetQueueCount(mq) <= limit);
    ttrue(mqttIsConnected(mq));
    teq(mq->error, 0);

    fb->ackPublish = 1;
    closeClient(mq, sock);
}

static int throttledRc;
static int throttledDone;

static void throttledPublisher(void *arg)
{
    throttledRc = mqttPublish((Mqtt*) arg, "x", 1, 0, MQTT_WAIT_NONE, "t/x");
    throttledDone = 1;
}

/*
    Freeing the client while a publisher sleeps in the throttle delay must defer the teardown until
    the publisher wakes, and the publisher must then fail rather than use the freed client
 */
static void testFreeDuringThrottle(void)
{
    RSocket *sock;
    Mqtt    *mq;

    throttledRc = throttledDone = 0;
    mq = openClient("robust-throttle", &sock);
    mqttThrottle(mq);

    tcall(rSpawnFiber("robust-throttled", throttledPublisher, mq), 0);
    rSleep(10);
    ttrue(!throttledDone);
    mqttFree(mq);

    WAIT_UNTIL(throttledDone, 5000);
    ttrue(throttledDone);
    ttrue(throttledRc < 0);
    rFreeSocket(sock);
    WAIT_UNTIL(!fb->running, 2000);
}

static void fiberMain(void *data)
{
    fb = fbOpen();
    ttrue(fb);

    testDeliveryBurst();
    testReceiveBufferBounded();
    testPartialPacketDrain();
    testSingleResumeOnTeardown();
    testFreeMarksDeadBeforeWaking();
    testConnectEventCancelled();
    testConnectEventCleared();
    testErrorKeepsRootCause();
    testReconnectFlushesBuffer();
    testUnsubscribeWithQueuedDelivery();
    testDeferredFreeDetachesSocket();
    testDeliveryBacklogBounded();
    testInboundQos2Bounded();
    testOutboundQueueBounded();
    testFreeDuringThrottle();

    fbClose(fb);
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */

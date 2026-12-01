/*
  RPClite loopback test: timeouts + nil-result calls on a single board.

  Target: Arduino Nano ESP32 (ESP32-S3, dual core, FreeRTOS).
  Client runs in loop()/setup() (core 1), server runs in its own FreeRTOS task (core 0).
  The two talk through an in-memory loopback transport (two ring buffers), no wires needed.

  Requires in client.h (after the includes):
      using NilResult = MsgPack::object::nil_t;

  Open the Serial Monitor at 115200.
*/

#define RPCLITE_TIMEOUT_SUPPORT 0

#include <Arduino_RPClite.h>

// ---------------------------------------------------------------------------
// Loopback transport
// ---------------------------------------------------------------------------

// Single-producer / single-consumer byte FIFO, guarded by a spinlock so it is
// safe across the two cores.
class RingBuffer {
public:
    static constexpr size_t N = 1024;

    size_t available() {
        portENTER_CRITICAL(&mux);
        size_t n = count;
        portEXIT_CRITICAL(&mux);
        return n;
    }

    size_t push(const uint8_t* data, size_t size) {
        portENTER_CRITICAL(&mux);
        size_t n = 0;
        while (n < size && count < N) {
            buf[head] = data[n++];
            head = (head + 1) % N;
            count++;
        }
        portEXIT_CRITICAL(&mux);
        return n;
    }

    size_t pop(uint8_t* data, size_t size) {
        portENTER_CRITICAL(&mux);
        size_t n = 0;
        while (n < size && count > 0) {
            data[n++] = buf[tail];
            tail = (tail + 1) % N;
            count--;
        }
        portEXIT_CRITICAL(&mux);
        return n;
    }

private:
    uint8_t buf[N];
    size_t head = 0, tail = 0, count = 0;
    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
};

// One end of the loopback: reads from `rx`, writes to `tx`.
class LoopbackTransport : public ITransport {
public:
    LoopbackTransport(RingBuffer& rx, RingBuffer& tx) : _rx(rx), _tx(tx) {}

    bool available() override { return _rx.available() > 0; }

    size_t read(uint8_t* buffer, size_t size) override { return _rx.pop(buffer, size); }

    size_t write(const uint8_t* data, size_t size) override { return _tx.push(data, size); }

    size_t read_byte(uint8_t& r) override { return _rx.pop(&r, 1); }

    void flush() override {}  // in-memory FIFO, nothing to flush

private:
    RingBuffer& _rx;
    RingBuffer& _tx;
};

RingBuffer clientToServer;
RingBuffer serverToClient;

LoopbackTransport clientSide(serverToClient, clientToServer);
LoopbackTransport serverSide(clientToServer, serverToClient);

RPCClient client(clientSide);
RPCServer server(serverSide);

// ---------------------------------------------------------------------------
// Server-side handlers
// ---------------------------------------------------------------------------

volatile bool g_flag = false;
volatile int g_pings = 0;

void set_flag(bool v) { g_flag = v; }          // returns nothing -> nil on the wire
void ping() { g_pings = g_pings + 1; }         // no args, returns nothing
int add(int a, int b) { return a + b; }
int slow(int ms) {                             // simulates a long-running handler
    vTaskDelay(pdMS_TO_TICKS(ms));
    return ms;
}

// ---------------------------------------------------------------------------
// Server task
// ---------------------------------------------------------------------------

volatile bool g_serverPaused = false;

void serverTask(void*) {
    for (;;) {
        if (!g_serverPaused) server.run();
        vTaskDelay(1);  // yield
    }
}

// ---------------------------------------------------------------------------
// Tiny test harness
// ---------------------------------------------------------------------------

static int g_passed = 0;
static int g_failed = 0;

static void check(const char* name, bool ok) {
    Serial.print(ok ? "[PASS] " : "[FAIL] ");
    Serial.println(name);
    ok ? g_passed++ : g_failed++;
}

static void printErr(const char* label) {
    Serial.print("       ");
    Serial.print(label);
    Serial.print(": code=");
    Serial.print((int)client.lastError.code);
    Serial.print(" traceback=");
    Serial.println(client.lastError.traceback);
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

void test_sanity_return_value() {
    client.setTimeout(500);
    int result = 0;
    bool ok = client.call("add", result, 2, 3);
    check("call returning a value (add 2+3)", ok && result == 5);
    if (!ok) printErr("add");
}

void test_nil_result_with_args() {
    client.setTimeout(500);
    g_flag = false;
    NilResult ignored;
    bool ok = client.call("set_flag", ignored, true);
    check("NilResult: call to void handler with args succeeds", ok && g_flag);
    if (!ok) printErr("set_flag");
}

void test_nil_result_no_args() {
    client.setTimeout(500);
    int before = g_pings;
    NilResult ignored;
    bool ok = client.call("ping", ignored);
    check("NilResult: call to void handler without args succeeds", ok && g_pings == before + 1);
    if (!ok) printErr("ping");
}

void test_notify() {
    g_flag = false;
    client.notify("set_flag", true);
    delay(100);  // notifications have no response, give the server time
    check("notify reaches the server", g_flag);
}

void test_timeout_fires() {
    client.setTimeout(100);
    int result = 0;
    uint32_t t0 = millis();
    bool ok = client.call("slow", result, 500);
    uint32_t elapsed = millis() - t0;

    check("timeout: call returns false", !ok);
    check("timeout: error code is TIMEOUT_ERR", client.lastError.code == TIMEOUT_ERR);
    check("timeout: elapsed ~100 ms (100..250)", elapsed >= 100 && elapsed <= 250);
    Serial.print("       elapsed=");
    Serial.println(elapsed);
}

void test_recovery_after_timeout() {
    // The slow handler is still running / will send a late response for a
    // cancelled id. Let it finish, then make sure the link still works.
    delay(700);
    client.setTimeout(500);
    int result = 0;
    bool ok = client.call("add", result, 10, 20);
    check("recovery: next call works after a timed-out one", ok && result == 30);
    if (!ok) printErr("add after timeout");
}

void test_slow_within_timeout() {
    client.setTimeout(500);
    int result = 0;
    bool ok = client.call("slow", result, 50);
    check("slow call finishing inside the timeout succeeds", ok && result == 50);
    if (!ok) printErr("slow(50)");
}

void test_timeout_disabled() {
    client.setTimeout(0);  // 0 = wait forever
    int result = 0;
    uint32_t t0 = millis();
    bool ok = client.call("slow", result, 300);
    uint32_t elapsed = millis() - t0;
    check("timeout 0 waits for the response", ok && result == 300 && elapsed >= 300);
}

void test_server_not_running() {
    g_serverPaused = true;
    delay(20);  // let the server task notice

    client.setTimeout(100);
    int result = 0;
    bool ok = client.call("add", result, 1, 1);
    check("no server: call times out", !ok && client.lastError.code == TIMEOUT_ERR);

    // Resume: the server now processes the stale request and answers a cancelled id.
    g_serverPaused = false;
    delay(200);

    client.setTimeout(500);
    ok = client.call("add", result, 4, 4);
    check("no server: link recovers once the server is back", ok && result == 8);
    if (!ok) printErr("add after server resume");
}

void test_timeout_with_nil_result() {
    // Timeout path must also work when the expected result is nil.
    client.setTimeout(100);
    g_serverPaused = true;
    delay(20);
    NilResult ignored;
    bool ok = client.call("set_flag", ignored, true);
    check("NilResult + timeout: returns false with TIMEOUT_ERR",
          !ok && client.lastError.code == TIMEOUT_ERR);
    g_serverPaused = false;
    delay(200);
}

// ---------------------------------------------------------------------------

void setup() {
    Serial.begin(115200);
    uint32_t start = millis();
    while (!Serial && millis() - start < 5000) delay(10);

    Serial.println();
    Serial.println("=== RPClite loopback test ===");

    if (!client || !server) {
        Serial.println("Client/server decoder not available (RPCLITE_MAX_TRANSPORTS too low?)");
        return;
    }

    server.bind("set_flag", set_flag);
    server.bind("ping", ping);
    server.bind("add", add);
    server.bind("slow", slow);

    // Server on core 0, client (Arduino loop task) stays on core 1.
    xTaskCreatePinnedToCore(serverTask, "rpc_server", 8192, nullptr, 1, nullptr, 0);
    delay(50);

    test_sanity_return_value();
    test_nil_result_with_args();
    test_nil_result_no_args();
    test_notify();
    test_timeout_fires();
    test_recovery_after_timeout();
    test_slow_within_timeout();
    test_timeout_disabled();
    test_server_not_running();
    test_timeout_with_nil_result();

    Serial.print("Dropped packets: ");Serial.println(client.get_discarded_packets());

    Serial.println();
    Serial.print("Passed: ");
    Serial.print(g_passed);
    Serial.print("  Failed: ");
    Serial.println(g_failed);
    Serial.println(g_failed == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
}

void loop() {
    delay(1000);
}
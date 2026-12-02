/*
    This file is part of the Arduino_RPClite library.

    Copyright (C) Arduino s.r.l. and/or its affiliated companies

    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at http://mozilla.org/MPL/2.0/.

*/

#include <Arduino_RPClite.h>
#include "DummyTransport.h"

// Set to true to dump the decoder state after every step (always dumped on failure)
static constexpr bool VERBOSE = false;

// Max decode() calls allowed while waiting for a packet / response
static constexpr uint8_t MAX_DECODE_ITERATIONS = 20;

// Shorthand
MsgPack::Packer packer;
DummyTransport dummy_transport(packer.data(), packer.size());
RpcDecoder<>* decoder = (RpcDecoder<>*)RpcDecoderManager::getInstance().getDecoder(dummy_transport);

// Size in bytes of a [1, id, nil, <1-byte value>] response
static constexpr size_t SMALL_RESPONSE_SIZE = 5;

/* ------------------------------------------------------------------ */
/* Mini test framework                                                 */
/* ------------------------------------------------------------------ */

static bool     g_test_failed  = false;
static uint32_t g_checks_total = 0;
static uint32_t g_checks_failed = 0;

void print_buf() {
    Serial.print("  packer buf size: ");
    Serial.print(packer.size());
    Serial.print(" - ");
    for (size_t i = 0; i < packer.size(); i++) {
        Serial.print(packer.data()[i], HEX);
        Serial.print(" ");
    }
    Serial.println();
}

void print_decoder_state() {
    Serial.print("  decoder raw buffer: ");
    for (size_t i = 0; i < decoder->_bytes_stored; i++) {
        Serial.print(decoder->_raw_buffer[i], HEX);
        Serial.print(" ");
    }
    Serial.print("| stored: ");            Serial.print(decoder->_bytes_stored);
    Serial.print(" | packet_type: ");      Serial.print(decoder->_packet_type);
    Serial.print(" | packet_size: ");      Serial.print(decoder->_packet_size);
    Serial.print(" | response_offset: ");  Serial.print(decoder->_response_offset);
    Serial.print(" | response_size: ");    Serial.print(decoder->_response_size);
    Serial.print(" | msg_id: ");           Serial.print(decoder->_msg_id);
    Serial.print(" | discarded_packets: ");Serial.print(decoder->_discarded_packets);
    Serial.print(" | dropped_bytes: ");    Serial.println(decoder->_dropped_bytes);
}

// Returns the condition so callers can bail out: if (!check(...)) return;
bool check(bool condition, const char* msg) {
    g_checks_total++;
    if (!condition) {
        g_checks_failed++;
        g_test_failed = true;
        Serial.print("  [FAIL] ");
        Serial.println(msg);
        print_decoder_state();
    }
    return condition;
}

bool checkEq(size_t actual, size_t expected, const char* msg) {
    g_checks_total++;
    if (actual != expected) {
        g_checks_failed++;
        g_test_failed = true;
        Serial.print("  [FAIL] ");
        Serial.print(msg);
        Serial.print(" (expected ");
        Serial.print(expected);
        Serial.print(", got ");
        Serial.print(actual);
        Serial.println(")");
        print_decoder_state();
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

// Feed the packer content to the decoder through the dummy transport
void loadBuffer() {
    if (VERBOSE) print_buf();
    dummy_transport.reset(packer.data(), packer.size());
    decoder->reset();
}

bool pumpUntilPacket() {
    for (uint8_t i = 0; i < MAX_DECODE_ITERATIONS && !decoder->packet_incoming(); i++) {
        decoder->decode();
        if (VERBOSE) print_decoder_state();
    }
    return decoder->packet_incoming();
}

bool pumpUntilResponse() {
    for (uint8_t i = 0; i < MAX_DECODE_ITERATIONS && !decoder->response_queued(); i++) {
        decoder->decode();
        if (VERBOSE) print_decoder_state();
    }
    return decoder->response_queued();
}

// Garbage must have been dropped or discarded by the decoder
bool garbageWasHandled() {
    return decoder->_dropped_bytes > 0 || decoder->_discarded_packets > 0;
}

/* ------------------------------------------------------------------ */
/* Generic scenarios                                                   */
/* ------------------------------------------------------------------ */

// A packet must become available. If expected_size != 0 its size is verified too.
void scenarioPacketDetected(size_t expected_size = 0) {
    loadBuffer();
    if (!check(pumpUntilPacket(), "packet not detected")) return;
    size_t size = decoder->get_packet_size();
    check(size > 0, "packet size is 0");
    if (expected_size) checkEq(size, expected_size, "1st packet size");
}

// 1st packet + queued response (2nd packet) which is consumed from the middle of the buffer
void scenarioConsumeMiddle(size_t expected_2nd_pack_size) {
    loadBuffer();
    if (!check(pumpUntilPacket(), "packet not detected")) return;
    size_t pack_size = decoder->get_packet_size();

    if (!check(pumpUntilResponse(), "response not queued")) return;
    if (!checkEq(decoder->_response_offset, pack_size, "response offset")) return;
    if (!checkEq(decoder->_response_size, expected_2nd_pack_size, "response size")) return;

    size_t stored_before = decoder->_bytes_stored;
    size_t resp_size     = decoder->_response_size;
    size_t resp_offset   = decoder->_response_offset;

    decoder->consume(resp_size, resp_offset);

    checkEq(decoder->_bytes_stored, stored_before - resp_size, "bytes stored after consume");
}

// Pop the 1st packet: the response must move to the top of the buffer
void scenarioPopFirst(size_t expected_2nd_pack_size) {
    loadBuffer();
    if (!check(pumpUntilPacket(), "packet not detected")) return;
    if (!check(pumpUntilResponse(), "response not queued")) return;

    size_t pack_size     = decoder->get_packet_size();
    size_t stored_before = decoder->_bytes_stored;

    uint8_t temp_buffer[512];
    decoder->pop_packet(temp_buffer, sizeof(temp_buffer));
    decoder->decode();

    check(decoder->_bytes_stored <= stored_before - pack_size, "popped bytes were not removed");

    if (!check(decoder->response_queued(), "response no longer queued after pop")) return;
    if (!checkEq(decoder->_response_offset, 0, "response offset after pop")) return;
    if (!checkEq(decoder->_response_size, expected_2nd_pack_size, "response size after pop")) return;

    size_t resp_size = decoder->_response_size;
    stored_before    = decoder->_bytes_stored;
    decoder->consume(resp_size, decoder->_response_offset);
    checkEq(decoder->_bytes_stored, stored_before - resp_size, "bytes stored after consume");
}

// Read the response with the given msg_id. If expect_on_top the response must be the 1st packet.
void scenarioGetResponse(size_t expected_resp_size, int msg_id, int expected_result, bool expect_on_top) {
    loadBuffer();
    if (!check(pumpUntilPacket(), "packet not detected")) return;
    size_t pack_size = decoder->get_packet_size();

    if (!check(pumpUntilResponse(), "response not queued")) return;

    size_t expected_offset = expect_on_top ? 0 : pack_size;
    if (!checkEq(decoder->_response_offset, expected_offset, "response offset")) return;
    if (!checkEq(decoder->_response_size, expected_resp_size, "response size")) return;

    int res = 0;
    RpcError err;
    if (!check(decoder->get_response(msg_id, res, err), "get_response returned false")) return;
    checkEq((size_t)res, (size_t)expected_result, "response result");
}

/* ------------------------------------------------------------------ */
/* Error tests                                                         */
/* ------------------------------------------------------------------ */

// RpcDecoder should discard pure ascii streams without hanging
void testWelcomeString() {
    packer.clear();

    MsgPack::arr_size_t req_sz(4);
    MsgPack::arr_size_t param_sz(1);

    uint8_t ascii[] = {65, 32, 119, 101, 108, 99, 111, 109, 101, 32, 109, 101, 115, 115, 97, 103, 101};
    for (auto& c : ascii) { packer.serialize(c); }
    packer.serialize(req_sz, 0, 1, "simple", param_sz, 4);

    scenarioPacketDetected();
    check(garbageWasHandled(), "ascii prefix was not dropped/discarded");
}

// RpcDecoder should discard invalid arrays
void testInvalidArray() {
    packer.clear();

    MsgPack::arr_size_t req_sz(4);
    MsgPack::arr_size_t param_sz(1);
    int invalid_type = 5;
    packer.serialize(req_sz, invalid_type, 1, "invalid", param_sz, 5);

    packer.serialize(req_sz, 0, 1, "simple", param_sz, 4);

    scenarioPacketDetected();
    check(garbageWasHandled(), "invalid array was not dropped/discarded");
}

// RpcDecoder should discard ascii in the middle and recover both the request and the response
void testAsciiInTheMiddle() {
    packer.clear();

    MsgPack::arr_size_t req_sz(4);
    MsgPack::arr_size_t resp_sz(4);
    MsgPack::arr_size_t param_sz(1);
    MsgPack::object::nil_t nil;

    packer.serialize(req_sz, 0, 1, "simple", param_sz, 4);
    uint8_t ascii[] = {65, 32, 119, 101, 108, 99, 111, 109, 101, 32, 109, 101, 115, 115, 97, 103, 101};
    for (auto& c : ascii) { packer.serialize(c); }
    packer.serialize(resp_sz, 1, 10, nil, true);

    scenarioConsumeMiddle(SMALL_RESPONSE_SIZE);
}

/* ------------------------------------------------------------------ */
/* Nested / complex structure tests                                    */
/* ------------------------------------------------------------------ */

void testNestedArrayRequest() {
    packer.clear();
    MsgPack::arr_size_t outer_arr(3);
    MsgPack::arr_size_t inner_arr(2);
    MsgPack::arr_size_t req_sz(4);

    packer.serialize(req_sz, 0, 1, "nested_array", outer_arr, 1, inner_arr, 2, 3, 4);
    scenarioPacketDetected(packer.size());
}

void testMapRequest() {
    packer.clear();
    MsgPack::arr_size_t params(1);
    MsgPack::map_size_t main_map(3);
    MsgPack::arr_size_t arr_b(2);
    MsgPack::map_size_t inner_map(1);
    MsgPack::arr_size_t req_sz(4);

    packer.serialize(req_sz, 0, 1, "map_param", params, main_map,
                     "a", 1,
                     "b", arr_b, 10, 20,
                     "c", inner_map, "d", 4);
    scenarioPacketDetected(packer.size());
}

void testNestedReturn() {
    packer.clear();
    MsgPack::arr_size_t ret_arr(2);
    MsgPack::map_size_t map_ret(2);
    MsgPack::arr_size_t arr_x(2);
    MsgPack::arr_size_t resp_sz(4);
    MsgPack::object::nil_t nil;

    packer.serialize(resp_sz, 1, 1, nil,
                     ret_arr, 1,
                     map_ret, "x", arr_x, 100, 200, "y", true);
    scenarioPacketDetected(packer.size());
}

void testDeepNestedStructure() {
    packer.clear();
    MsgPack::arr_size_t top_arr(1);
    MsgPack::map_size_t map_a(1);
    MsgPack::arr_size_t arr_a(1);
    MsgPack::map_size_t map_b(1);
    MsgPack::arr_size_t arr_b(1);
    MsgPack::arr_size_t req_sz(4);

    packer.serialize(req_sz, 0, 1, "deep_nested", top_arr,
                     map_a, "a", arr_a,
                     map_b, "b", arr_b, 42);
    scenarioPacketDetected(packer.size());
}

void testArrayOfMapsResponse() {
    packer.clear();
    MsgPack::map_size_t map1(1), map2(1), map3(1);
    MsgPack::arr_size_t arr_maps(3);
    MsgPack::arr_size_t resp_sz(4);
    MsgPack::object::nil_t nil;

    packer.serialize(resp_sz, 1, 1, nil,
                     arr_maps,
                       map1, "k", 1,
                       map2, "k", 2,
                       map3, "k", 3);
    scenarioPacketDetected(packer.size());
}

/* ------------------------------------------------------------------ */
/* Multiple packets in one buffer                                      */
/* ------------------------------------------------------------------ */

// Fills the packer with: request, response (id 1, result `result`), request
// Returns the size of the 1st request
size_t fillRequestResponseRequest(int result) {
    packer.clear();
    MsgPack::arr_size_t req_sz(4);
    MsgPack::arr_size_t par_sz(2);
    MsgPack::arr_size_t resp_sz(4);
    MsgPack::object::nil_t nil;

    // 1st request
    packer.serialize(req_sz, 0, 1, "sum", par_sz, 10, 20);
    size_t first_size = packer.size();
    // 2nd response
    packer.serialize(resp_sz, 1, 1, nil, result);
    // 3rd request
    packer.serialize(req_sz, 0, 2, "echo", par_sz, "Hello", true);

    return first_size;
}

void testMultipleRpcPacketsFirstSize() {
    size_t first_size = fillRequestResponseRequest(42);
    scenarioPacketDetected(first_size);
}

void testMultipleRpcPacketsConsumeMiddle() {
    fillRequestResponseRequest(42);
    scenarioConsumeMiddle(SMALL_RESPONSE_SIZE);
}

// Pop the 1st request and then the 2nd response
void testPopRpcPackets() {
    fillRequestResponseRequest(42);
    scenarioPopFirst(SMALL_RESPONSE_SIZE);
}

// The response is in the middle of the buffer
void testGetResponsePacket() {
    fillRequestResponseRequest(101);
    scenarioGetResponse(SMALL_RESPONSE_SIZE, 1, 101, false);
}

// The response is on top of the buffer
void testGetTopResponsePacket() {
    packer.clear();
    MsgPack::arr_size_t req_sz(4);
    MsgPack::arr_size_t par_sz(2);
    MsgPack::arr_size_t resp_sz(4);
    MsgPack::object::nil_t nil;

    // 1st response
    packer.serialize(resp_sz, 1, 1, nil, 101);
    // 2nd request
    packer.serialize(req_sz, 0, 2, "echo", par_sz, "Hello", true);
    // 3rd request
    packer.serialize(req_sz, 0, 1, "sum", par_sz, 30, 30);

    scenarioGetResponse(SMALL_RESPONSE_SIZE, 1, 101, true);
}

/* ------------------------------------------------------------------ */
/* Binary / extension types                                            */
/* ------------------------------------------------------------------ */

void testBinaryParam() {
    packer.clear();
    MsgPack::arr_size_t params(1);
    MsgPack::arr_size_t req_sz(4);

    MsgPack::bin_t<uint8_t> bin_data {0x01, 0x23, 0x45, 0x67, 0x89};
    packer.serialize(req_sz, 0, 3, "binary", params, bin_data);

    scenarioPacketDetected(packer.size());
}

void testExtensionParam() {
    packer.clear();
    MsgPack::arr_size_t params(1);
    MsgPack::arr_size_t req_sz(4);

    int8_t ext_type = 42;
    uint8_t ext_payload[] = {0xDE, 0xAD, 0xBE, 0xEF};
    packer.serialize(req_sz, 0, 4, "extension", params,
                     MsgPack::object::ext(ext_type, ext_payload, sizeof(ext_payload)));

    scenarioPacketDetected(packer.size());
}

// Mix binary + ext + multiple RPCs
void testCombinedComplexBuffer() {
    packer.clear();
    MsgPack::arr_size_t req_sz(4);
    MsgPack::arr_size_t par_sz(3);
    MsgPack::object::nil_t nil;
    MsgPack::arr_size_t resp_sz(4);

    MsgPack::bin_t<uint8_t> bin_blob {0xAA, 0xBB, 0xCC};
    uint8_t ext_blob[] = {0xFE, 0xED};

    // Request with bin + ext + normal
    packer.serialize(req_sz, 0, 5, "combo", par_sz,
                     bin_blob,
                     MsgPack::object::ext(7, ext_blob, sizeof(ext_blob)),
                     999);
    size_t first_size = packer.size();

    // Response after that
    packer.serialize(resp_sz, 1, 5, nil, true);

    scenarioPacketDetected(first_size);
}

/* ------------------------------------------------------------------ */
/* Flush / Resync / Discard / Timeout                                  */
/* ------------------------------------------------------------------ */

void testFlush() {
    MsgPack::object::nil_t nil;
    packer.clear();

    // broken 1st REQ
    packer.serialize(MsgPack::arr_size_t(4), 0, 1);
    packer.serialize(MsgPack::arr_size_t(4), 1, 1, nil, 101);

    loadBuffer();
    decoder->decode();
    check(decoder->_bytes_stored > 0, "nothing was read from the transport");

    decoder->flush();

    checkEq(decoder->_bytes_stored, 0, "bytes stored after flush");
    check(!decoder->packet_incoming(), "packet still incoming after flush");
    check(!decoder->response_queued(), "response still queued after flush");
}

void testResync() {
    static const uint8_t raw[] = {
        0x94, 0x00, 0x4F, 0xA3, 0x61,
        0x94, 0x00, 0x50, 0xA3, 0x61, 0x64, 0x64, 0x92, 0x0A, 0x0B
    };

    decoder->reset();
    decoder->enableResync(false);
    dummy_transport.reset(raw, sizeof(raw));

    check(!decoder->packet_incoming(), "packet incoming before any decode");
    check(!decoder->response_queued(), "response queued before any decode");

    // Without resync the broken 1st packet must not let the 2nd one through
    decoder->decode();
    if (VERBOSE) print_decoder_state();

    // With resync the decoder must recover the valid request
    decoder->enableResync(true);
    check(pumpUntilPacket(), "valid request not recovered with resync enabled");
}

void testDiscard() {
    MsgPack::object::nil_t nil;
    packer.clear();

    packer.serialize(MsgPack::arr_size_t(4), 0, 1, "droppable", MsgPack::arr_size_t(1), 0);
    packer.serialize(MsgPack::arr_size_t(4), 1, 1, nil, 101);

    loadBuffer();
    decoder->decode();

    if (!check(decoder->packet_incoming(), "packet not detected before discard")) return;

    size_t discarded_before = decoder->_discarded_packets;
    decoder->discard();

    check(decoder->_discarded_packets > discarded_before, "discarded packets counter not incremented");
    check(!decoder->packet_incoming(), "packet still incoming after discard");

    // The response that followed the dropped request must still be processed
    check(pumpUntilResponse(), "response lost after discarding the previous packet");
}

void testTimeoutPendingRemoval() {
    const uint32_t timed_out_msg_id = 7;

    MsgPack::object::nil_t nil;
    packer.clear();
    packer.serialize(MsgPack::arr_size_t(4), 1, timed_out_msg_id, nil, 123);

    loadBuffer();

    decoder->set_pending_id(timed_out_msg_id);

    if (!check(decoder->remove_pending_id(timed_out_msg_id), "could not remove timed out msg_id from pending list")) return;

    decoder->decode();

    check(!decoder->response_queued(), "late timed-out response was still queued");
    check(decoder->get_discarded_packets() > 0, "late timed-out response was not discarded");
}

/* ------------------------------------------------------------------ */
/* Runner                                                              */
/* ------------------------------------------------------------------ */

struct TestCase {
    const char* name;
    void (*fn)();
};

static const TestCase TESTS[] = {
    // Errors
    {"Error: welcome string",                    testWelcomeString},
    {"Error: invalid array before request",      testInvalidArray},
    {"Error: ascii in the middle",               testAsciiInTheMiddle},
    // Nested
    {"Nested: array in request",                 testNestedArrayRequest},
    {"Nested: map in request",                   testMapRequest},
    {"Nested: return in response",               testNestedReturn},
    {"Nested: deep structure",                   testDeepNestedStructure},
    {"Nested: array of maps in response",        testArrayOfMapsResponse},
    // Multiple packets
    {"Multi: 1st packet size",                   testMultipleRpcPacketsFirstSize},
    {"Multi: mid-buffer consume",                testMultipleRpcPacketsConsumeMiddle},
    {"Multi: pop first packet",                  testPopRpcPackets},
    {"Multi: get response (middle)",             testGetResponsePacket},
    {"Multi: get response (top)",                testGetTopResponsePacket},
    // Types
    {"Types: binary parameter",                  testBinaryParam},
    {"Types: extension parameter",               testExtensionParam},
    {"Types: mixed bin/ext + multiple RPCs",     testCombinedComplexBuffer},
    // Buffer management
    {"Buffer: flush",                            testFlush},
    {"Buffer: resync",                           testResync},
    {"Buffer: discard",                          testDiscard},
    {"Buffer: timeout removes pending msg_id",   testTimeoutPendingRemoval},
};

static constexpr size_t NUM_TESTS = sizeof(TESTS) / sizeof(TESTS[0]);

void runAllTests() {
    bool failed[NUM_TESTS] = {false};
    size_t passed = 0;

    for (size_t i = 0; i < NUM_TESTS; i++) {
        g_test_failed = false;

        Serial.print("[ RUN  ] ");
        Serial.println(TESTS[i].name);

        TESTS[i].fn();

        if (g_test_failed) {
            failed[i] = true;
            Serial.print("[ FAIL ] ");
        } else {
            passed++;
            Serial.print("[  OK  ] ");
        }
        Serial.println(TESTS[i].name);
    }

    Serial.println();
    Serial.println("=========== Test summary ===========");
    Serial.print("Tests:  "); Serial.print(NUM_TESTS);
    Serial.print(" | passed: "); Serial.print(passed);
    Serial.print(" | failed: "); Serial.println(NUM_TESTS - passed);
    Serial.print("Checks: "); Serial.print(g_checks_total);
    Serial.print(" | passed: "); Serial.print(g_checks_total - g_checks_failed);
    Serial.print(" | failed: "); Serial.println(g_checks_failed);

    if (passed != NUM_TESTS) {
        Serial.println("Failed tests:");
        for (size_t i = 0; i < NUM_TESTS; i++) {
            if (failed[i]) {
                Serial.print("  - ");
                Serial.println(TESTS[i].name);
            }
        }
        Serial.println("RESULT: FAILED");
    } else {
        Serial.println("RESULT: ALL TESTS PASSED");
    }
}

void setup() {
    Serial.begin(115200);
    while (!Serial);

    delay(1000);

    Serial.println("=== RPC Decoder Tests ===");
    runAllTests();
    Serial.println("=== All Tests Completed ===");
}

void loop() {
    // No repeated logic needed
}
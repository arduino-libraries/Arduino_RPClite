/*
    This file is part of the Arduino_RPClite library.

    Copyright (C) Arduino s.r.l. and/or its affiliated companies

    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at http://mozilla.org/MPL/2.0/.
    
*/

#define RPCLITE_TIMEOUT_SUPPORT 0

#include <Arduino_RPClite.h>
#include "DummyTransport.h"
#include "decoder_tester.h"

// Shorthand
MsgPack::Packer packer;
DummyTransport dummy_transport(packer.data(), packer.size());
RpcDecoder<>* decoder = (RpcDecoder<>*)RpcDecoderManager::getInstance().getDecoder(dummy_transport);
DecoderTester tester(*decoder);

void print_buf() {
    Serial.print("buf size: ");
    Serial.print(packer.size());
    Serial.print(" - ");

    for (size_t i=0; i<packer.size(); i++){
        Serial.print(packer.data()[i], HEX);
        Serial.print(" ");
    }
    Serial.println(" ");
}

void runDecoderTest(const char* label) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  while (!decoder->packet_incoming()) {
    Serial.println("Packet not ready");
    decoder->decode();
    tester.print_raw_buf();
    delay(50);
  }

  size_t pack_size = decoder->get_packet_size();
  Serial.print("1st Packet size: ");
  Serial.println(pack_size);

  Serial.println("-- Done --\n");
}

void runDecoderConsumeTest(const char* label, size_t expected_2nd_pack_size) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  while (!decoder->packet_incoming()) {
    Serial.println("Packet not ready");
    decoder->decode();
    delay(50);
  }

  tester.first_response_info();

  while (!decoder->response_queued()) {
    Serial.println("1st response not ready");
    decoder->decode();
    delay(50);
  }

  size_t pack_size = decoder->get_packet_size();
  Serial.print("1st Packet size: ");
  Serial.println(pack_size);

  tester.first_response_info();

  if ((tester.get_response_offset()!=pack_size)||(tester.get_response_size()!=expected_2nd_pack_size)) {
    Serial.println("ERROR parsing 1st response\n");
    return;
  }

  Serial.print("Consuming 2nd packet of given size: ");
  Serial.println(tester.get_response_size());

  tester.crop_bytes(tester.get_response_size(), tester.get_response_offset());

  tester.print_raw_buf();

  Serial.println("-- Done --\n");
}

void runDecoderPopFirstTest(const char* label, size_t expected_2nd_pack_size) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  while (!decoder->packet_incoming()) {
    Serial.println("Packet not ready");
    decoder->decode();
    delay(50);
  }

  while (!decoder->response_queued()) {
    Serial.println("1st response not ready");
    decoder->decode();
    delay(50);
  }

  tester.first_response_info();

  size_t pack_size = decoder->get_packet_size();
  Serial.print("Consuming 1st Packet of size: ");
  Serial.println(pack_size);
  tester.pop_first();
  decoder->decode();
  tester.print_raw_buf();

  tester.first_response_info();

  if ((tester.get_response_offset()!=0)||(tester.get_response_size()!=expected_2nd_pack_size)) {
    Serial.println("ERROR moving 1st response\n");
    return;
  }

  Serial.print("Consuming 2nd packet of given size: ");
  Serial.println(tester.get_response_size());

  tester.crop_bytes(tester.get_response_size(), tester.get_response_offset());

  tester.print_raw_buf();
  tester.first_response_info();

  Serial.println("-- Done --\n");
}

void runDecoderGetResponseTest(const char* label, size_t expected_2nd_pack_size, int _id) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  while (!decoder->packet_incoming()) {
    Serial.println("Packet not ready");
    decoder->decode();
    delay(50);
  }

  tester.first_response_info();

  while (!decoder->response_queued()) {
    Serial.println("1st response not ready");
    decoder->decode();
    delay(50);
  }

  size_t pack_size = decoder->get_packet_size();
  Serial.print("1st Packet size: ");
  Serial.println(pack_size);

  tester.first_response_info();

  if ((tester.get_response_offset()!=pack_size)||(tester.get_response_size()!=expected_2nd_pack_size)) {
    Serial.println("ERROR parsing 1st response\n");
    return;
  }

  Serial.print("Getting response (2nd packet) size: ");
  Serial.println(tester.get_response_size());

  int res;
  RpcError _err;
  tester.get_response(_id, res, _err);

  Serial.print("Result: ");
  Serial.println(res);

  tester.print_raw_buf();

  Serial.println("-- Done --\n");
}


void runDecoderGetTopResponseTest(const char* label, size_t expected_size, int _id) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  while (!decoder->packet_incoming()) {
    Serial.println("Packet not ready");
    decoder->decode();
    delay(50);
  }

  tester.first_response_info();

  while (!decoder->response_queued()) {
    Serial.println("1st response not ready");
    decoder->decode();
    delay(50);
  }

  size_t pack_size = decoder->get_packet_size();
  Serial.print("1st Packet size: ");
  Serial.println(pack_size);

  tester.first_response_info();

  if ((tester.get_response_offset()!=0)||(tester.get_response_size()!=expected_size)) {
    Serial.println("ERROR parsing 1st response\n");
    return;
  }

  Serial.print("Getting response size: ");
  Serial.println(tester.get_response_size());

  int res;
  RpcError _err;
  tester.get_response(_id, res, _err);

  Serial.print("Result: ");
  Serial.println(res);

  tester.print_raw_buf();

  tester.first_response_info();

  Serial.println("-- Done --\n");
}

void runDecoderFlushTest(const char* label) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  decoder->decode();

  tester.print_raw_buf();

  if (!decoder->packet_incoming()) {Serial.println("No packet");} else {Serial.println("Packet incoming");}
  if (!decoder->response_queued()) {Serial.println("No response");} else {Serial.println("Response queued");}

  decoder->flush();

  tester.print_raw_buf();

  Serial.println("-- Done --\n");
}

void runDecoderResyncTest(const char* label) {
  Serial.println(label);

  static const uint8_t raw[] = {
    0x94, 0x00, 0x4F, 0xA3, 0x61,
    0x94, 0x00, 0x50, 0xA3, 0x61, 0x64, 0x64, 0x92, 0x0A, 0x0B
  };

  decoder->enableResync(false);
  dummy_transport.reset(raw, sizeof(raw));
  tester.print_raw_buf();

  if (!decoder->packet_incoming()) {Serial.println("No packet");} else {Serial.println("Packet incoming");}
  if (!decoder->response_queued()) {Serial.println("No response");} else {Serial.println("Response queued");}

  decoder->decode();
  tester.print_raw_buf();

  decoder->enableResync(true);
  decoder->decode();
  tester.print_raw_buf();

  Serial.println("-- Done --\n");
}

void runDecoderDiscardTest(const char* label) {
  Serial.println(label);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  decoder->decode();

  tester.print_raw_buf();

  if (!decoder->packet_incoming()) {Serial.println("No packet");} else {Serial.println("Packet incoming");}
  if (!decoder->response_queued()) {Serial.println("No response");} else {Serial.println("Response queued");}

  decoder->discard();

  tester.print_raw_buf();

  decoder->decode();

  tester.print_raw_buf();

  Serial.println("-- Done --\n");
}

void runDecoderTimeoutPendingRemovalTest(const char* label) {
  Serial.println(label);

  const uint32_t timed_out_msg_id = 7;

  MsgPack::object::nil_t nil;
  packer.clear();
  packer.serialize(MsgPack::arr_size_t(4), 1, timed_out_msg_id, nil, 123);

  print_buf();
  dummy_transport.reset(packer.data(), packer.size());
  tester.reset();

  tester.set_pending_id(timed_out_msg_id);

  Serial.print("Pending IDs before timeout removal: ");
  Serial.println(tester.get_pending_id_list_size());

  decoder->decode();

  if (!tester.remove_pending_id(timed_out_msg_id)) {
    Serial.println("ERROR removing timed out msg_id from pending list");
    return;
  }

  Serial.print("Pending IDs after timeout removal: ");
  Serial.println(tester.get_pending_id_list_size());

  decoder->decode();

  tester.print_raw_buf();

  if (decoder->response_queued()) {
    Serial.println("ERROR late timed-out response was still queued");
    return;
  }

  if (decoder->get_discarded_packets() == 0) {
    Serial.println("ERROR late timed-out response was not discarded");
    return;
  }

  Serial.println("Late timed-out response discarded correctly");
  Serial.println("-- Done --\n");
}

void testWelcomeString() {
  packer.clear();

  MsgPack::arr_size_t req_sz(4);
  MsgPack::arr_size_t param_sz(1);

  uint8_t ascii[] = {65, 32, 119, 101, 108, 99, 111, 109, 101, 32, 109, 101, 115, 115, 97, 103, 101};
  for (auto& c : ascii) { packer.serialize(c); }
  packer.serialize(req_sz, 0, 1, "simple", param_sz, 4);

  Serial.println("RpcDecoder should discard pure ascii streams without hanging");

  runDecoderTest("== Test: Welcome String ==");
}

void testInvalidArray() {
  packer.clear();

  MsgPack::arr_size_t req_sz(4);
  MsgPack::arr_size_t param_sz(1);
  int invalid_type = 5;
  packer.serialize(req_sz, invalid_type, 1, "invalid", param_sz, 5);

  packer.serialize(req_sz, 0, 1, "simple", param_sz, 4);

  Serial.println("RpcDecoder should discard invalid arrays");

  runDecoderTest("== Test: Invalid array before request ==");
}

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

  Serial.println("RpcDecoder should discard pure ascii in the middle and recover both the request and the response");

  runDecoderConsumeTest("== Test: Request - ASCII - Response ==", 5);
}

void testNestedArrayRequest() {
  packer.clear();
  MsgPack::arr_size_t outer_arr(3);
  MsgPack::arr_size_t inner_arr(2);
  MsgPack::arr_size_t req_sz(4);

  packer.serialize(req_sz, 0, 1, "nested_array", outer_arr, 1, inner_arr, 2, 3, 4);
  runDecoderTest("== Test: Nested Array in Request ==");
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
  runDecoderTest("== Test: Map in Request ==");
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
  runDecoderTest("== Test: Nested Return in Response ==");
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
  runDecoderTest("== Test: Deep Nested Request ==");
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
  runDecoderTest("== Test: Array of Maps in Response ==");
}

// Multiple RPCs in one buffer
void testMultipleRpcPackets() {
  packer.clear();
  MsgPack::arr_size_t req_sz(4);
  MsgPack::arr_size_t par_sz(2);
  MsgPack::arr_size_t resp_sz(4);
  MsgPack::object::nil_t nil;

  // 1st request
  packer.serialize(req_sz, 0, 1, "sum", par_sz, 10, 20);
  // 2nd response
  packer.serialize(resp_sz, 1, 1, nil, 42);
  // 3rd request
  packer.serialize(req_sz, 0, 2, "echo", par_sz, "Hello", true);

  runDecoderTest("== Test: Multiple RPCs in Buffer ==");

  runDecoderConsumeTest("== Test: Mid-buffer consume ==", 5);

}

// Multiple RPCs in one buffer. Pop the 1st request and then the 2nd response
void testPopRpcPackets() {
  packer.clear();
  MsgPack::arr_size_t req_sz(4);
  MsgPack::arr_size_t par_sz(2);
  MsgPack::arr_size_t resp_sz(4);
  MsgPack::object::nil_t nil;

  // 1st request
  packer.serialize(req_sz, 0, 1, "sum", par_sz, 10, 20);
  // 2nd response
  packer.serialize(resp_sz, 1, 1, nil, 42);
  // 3rd request
  packer.serialize(req_sz, 0, 2, "echo", par_sz, "Hello", true);

  runDecoderPopFirstTest("== Test: Pop-first packet ==", 5);

}

// Multiple RPCs in one buffer. Get the response in the buffer
void testGetResponsePacket() {
  packer.clear();
  MsgPack::arr_size_t req_sz(4);
  MsgPack::arr_size_t par_sz(2);
  MsgPack::arr_size_t resp_sz(4);
  MsgPack::object::nil_t nil;

  // 1st request
  packer.serialize(req_sz, 0, 1, "sum", par_sz, 10, 20);
  // 2nd response
  packer.serialize(resp_sz, 1, 1, nil, 101);
  // 3rd request
  packer.serialize(req_sz, 0, 2, "echo", par_sz, "Hello", true);

  runDecoderGetResponseTest("== Test: Get response packet ==", 5, 1);

}

// Multiple RPCs in one buffer. The response is top of the buffer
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

  runDecoderGetTopResponseTest("== Test: Get top response packet ==", 5, 1);

}

// Binary parameter (e.g., binary blob)
void testBinaryParam() {
  packer.clear();
  MsgPack::arr_size_t params(1);
  MsgPack::arr_size_t req_sz(4);

  MsgPack::bin_t<uint8_t> bin_data {0x01, 0x23, 0x45, 0x67, 0x89};
  packer.serialize(req_sz, 0, 3, "binary", params, bin_data);

  runDecoderTest("== Test: Binary Parameter ==");
}

// Extension type param (e.g., tagged binary format)
void testExtensionParam() {
  packer.clear();
  MsgPack::arr_size_t params(1);
  MsgPack::arr_size_t req_sz(4);

  int8_t ext_type = 42;
  uint8_t ext_payload[] = {0xDE, 0xAD, 0xBE, 0xEF};
  packer.serialize(req_sz, 0, 4, "extension", params, MsgPack::object::ext(ext_type, ext_payload, sizeof(ext_payload)));

  runDecoderTest("== Test: Extension Parameter ==");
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

  // Response after that
  packer.serialize(resp_sz, 1, 5, nil, true);

  runDecoderTest("== Test: Mixed Bin/Ext + Multiple RPCs ==");
}

void testFlush() {
  MsgPack::object::nil_t nil;
  packer.clear();

  // broken 1st REQ
  packer.serialize(MsgPack::arr_size_t(4), 0, 1);
  packer.serialize(MsgPack::arr_size_t(4), 1, 1, nil, 101);

  runDecoderFlushTest("== Test: Flush ==");
}

void testResync() {
  MsgPack::object::nil_t nil;
  packer.clear();

  runDecoderResyncTest("== Test: Resync ==");
}

void testDiscard() {
  MsgPack::object::nil_t nil;
  packer.clear();

  // broken 1st REQ
  packer.serialize(MsgPack::arr_size_t(4), 0, 1, "droppable", MsgPack::arr_size_t(1), 0);
  packer.serialize(MsgPack::arr_size_t(4), 1, 1, nil, 101);

  runDecoderDiscardTest("== Test: Discard ==");
}

void setup() {
  Serial.begin(115200);
  while(!Serial);

  delay(1000);
#if !RPCLITE_TIMEOUT_SUPPORT
  Serial.println("=== RPC Decoder Error Tests ===");
  testWelcomeString();
  testInvalidArray();
  testAsciiInTheMiddle();
  
  Serial.println("=== RPC Decoder Nested Tests ===");
  testNestedArrayRequest();
  testMapRequest();
  testNestedReturn();
  testDeepNestedStructure();
  testArrayOfMapsResponse();
  testMultipleRpcPackets();
  testPopRpcPackets();
  testGetResponsePacket();
  testGetTopResponsePacket();
  testBinaryParam();
  testExtensionParam();
  testCombinedComplexBuffer();

  testFlush();
  testResync();
  testDiscard();
#endif

#if RPCLITE_TIMEOUT_SUPPORT
  runDecoderTimeoutPendingRemovalTest("== Test: Timeout removes pending msg_id and drops late response ==");
#else
Serial.println("WARNING: runDecoderTimeoutPendingRemovalTest only available with RPCLITE_TIMEOUT_SUPPORT");
#endif

  Serial.println("=== All Tests Completed ===");
}

void loop() {
  // No repeated logic needed
}

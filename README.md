# Arduino_RPClite

A MessagePack RPC library for Arduino allows to create a client/server architecture using MessagePack as the serialization format. It follows the [MessagePack-RPC protocol specification](https://github.com/msgpack-rpc/msgpack-rpc/blob/master/spec.md). It is designed to be lightweight and easy to use, making it suitable for embedded systems and IoT applications.


## Server

```cpp
#include <Arduino_RPClite.h>

SerialTransport transport(Serial1);
RPCServer server(transport);

int add(int a, int b){
    return a+b;
}

String loopback(String message){
    return message;
}

class multiplier {
public:

    multiplier(){}
    static int mult(int a, int b){
        return a*b;
    }
};

void setup() {
    Serial1.begin(115200);
    Serial.begin(115200);

    server.bind("add", add);
    server.bind("loopback", loopback);
    server.bind("greeting", [] {return MsgPack::str_t ("This is a lambda function");}); // lambdas
    server.bind("multiplier", &multiplier::mult); // class methods
}

void loop() {
    server.run();
}

```

### Returning RPC errors
If surfacing managed user errors to the client is needed, the return type of a bound callback can be wrapped in a `RpcResponseWrapper<T>` template object.

```cpp
#include <Arduino_RPClite.h>

#define MY_ERR 0xAA

SerialTransport transport(Serial1);
RPCServer server(transport);

RpcResponseWrapper<float> divide(float a, float b) {
    RpcResponseWrapper<float> response;
    if (b == 0){
        return response.throw_err(MY_ERR, "Cannot divide by zero");
    }
    response.output = a / b;
    return response;
}

void setup() {
    Serial1.begin(115200);
    server.bind("divide", divide);
}

void loop() {
    server.run();
}
```

## Client

```cpp
#include <Arduino_RPClite.h>

SerialTransport transport(Serial1);
RPCClient client(transport);

void setup() {
    Serial1.begin(115200);

    pinMode(LED_BUILTIN, OUTPUT);

    Serial.begin(9600);
}

void loop() {

    bool ok;

    String response;
    ok = client.call("loopback", response, "Sending a greeting");
    if (ok) Serial.println(str_res);

    int sum_result;
    ok = client.call("add", sum_result, 2. 3);
    if (ok) Serial.println(sum_result);     // must print 5

    // ERROR handling
    float result;
    bool ok = client.call("unbound_method", result, 10.0);
    if (!ok) {
        Serial.print("Testing Server-side exception OK. ERR code: ");
        Serial.print(client.lastError.code);
        Serial.print(" ERR trace: ");
        Serial.println(client.lastError.traceback);
    }

}

```

### Client Timeout
A timeout can be set for client calls. No timeout is 0 (default).
Include `#define RPCLITE_TIMEOUT_SUPPORT 1` before including `Arduino_RPClite.h` to enable the timeout feature.
```cpp
#define RPCLITE_TIMEOUT_SUPPORT 1
#include <Arduino_RPClite.h>

SerialTransport transport(Serial1);
RPCClient client(transport);

void setup() {
    Serial.begin(115200);
    client.setTimeout(1000);
}

void loop() {
    NilResult result;
    bool ok = client.call("slow_function", result);
    if (!ok) {
        Serial.print("Testing timeout. ERR code: ");
        Serial.print(client.lastError.code);
        Serial.print(" ERR trace: ");
        Serial.println(client.lastError.traceback);
    }
}
```

## RPC Buffer size
The decoder buffer size can be set at compile time:
```cpp
#include <Arduino_RPClite.h>

#define MY_DECODER_BUFFER_SIZE 4092

SerialTransport transport(Serial1);
RPCClient client(RpcDecoderManager::getInstance().getDecoder<MY_DECODER_BUFFER_SIZE>(transport));

void setup() {
    ...
}

void loop() {
    ...
}

```

The max bytesize allocated for each incoming RPC can be fine-tuned by the server.run templated method:

```cpp
#include <Arduino_RPClite.h>
#define MY_DECODER_BUFFER_SIZE 2048
#define MY_RPC_BUFFER_SIZE 256

SerialTransport transport(Serial1);
RPCServer server(RpcDecoderManager::getInstance().getDecoder<MY_DECODER_BUFFER_SIZE>(transport));

void setup() {
    ...
}

void loop(){
    server.run<MY_RPC_BUFFER_SIZE>();
}
```

### Credits

This library is based on the MsgPack library by @hideakitai.

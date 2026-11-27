/*
    This file is part of the Arduino_RPClite library.

    Copyright (C) Arduino s.r.l. and/or its affiliated companies

    This Source Code Form is subject to the terms of the Mozilla Public
    License, v. 2.0. If a copy of the MPL was not distributed with this
    file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

#ifndef RPCLITE_PENDING_TRACKER_H
#define RPCLITE_PENDING_TRACKER_H

#include <stdint.h>

#ifndef RPCLITE_TIMEOUT_SUPPORT
#define RPCLITE_TIMEOUT_SUPPORT 0
#endif

#ifndef RPCLITE_MAX_PENDING_CALLS
#define RPCLITE_MAX_PENDING_CALLS  100
#endif

/**
 * Tracks the IDs of calls that have been sent and are waiting for a response.
 *
 * The default implementation is NOT thread safe.
 *
 * Thread safe implementations must keep critical sections short and must
 * never call back into the decoder, so the tracker lock stays a leaf lock.
 */
class IPendingTracker {
public:
    virtual ~IPendingTracker() = default;

    // Register an ID. Returns false if the tracker is full.
    virtual bool add(uint32_t id) = 0;

    // True if the ID is currently pending.
    virtual bool contains(uint32_t id) = 0;

    // Remove the ID if present. Returns true if it was present.
    virtual bool remove(uint32_t id) = 0;

    // Forget all pending IDs.
    virtual void clear() = 0;
};

// Tracking disabled: accepts everything, stores nothing.
class NullPendingTracker : public IPendingTracker {
public:
    bool add(uint32_t) override      { return true; }
    bool contains(uint32_t) override { return true; }
    bool remove(uint32_t) override   { return true; }
    void clear() override            {}
};

template<size_t N = RPCLITE_MAX_PENDING_CALLS>
class PendingTracker : public IPendingTracker {
public:
    bool add(uint32_t id) override {
        if (_size >= N) return false;
        _ids[_size++] = id;
        return true;
    }

    bool contains(uint32_t id) override {
        for (size_t i = 0; i < _size; i++) {
            if (_ids[i] == id) return true;
        }
        return false;
    }

    bool remove(uint32_t id) override {
        for (size_t i = 0; i < _size; i++) {
            if (_ids[i] == id) {
                _ids[i] = _ids[--_size];
                return true;
            }
        }
        return false;
    }

    void clear() override { _size = 0; }

private:
    uint32_t _ids[N]{};
    size_t _size = 0;
};

#endif

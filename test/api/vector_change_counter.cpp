// NOTE: this assumes neuronapi.h is on your CPLUS_INCLUDE_PATH
// nrn_vector_change_counter tracks every structural IvocVect mutation
// (resize, push_back, append, insrt, remove, clear, buffer_size, swap,
// PlayRecord/NetCon recording, and ~IvocVect destruction).
#include "neuronapi.h"
#include <array>
#include <cstdint>
#include <iostream>

using std::cerr;
using std::endl;

extern "C" void modl_reg() {}

static bool check(bool cond, const char* msg) {
    if (!cond) {
        cerr << "FAIL: " << msg << endl;
    }
    return cond;
}

int main(void) {
    static std::array<const char*, 4> argv = {"vector_change_counter",
                                              "-nogui",
                                              "-nopython",
                                              nullptr};
    nrn_init(3, argv.data());

    bool ok = true;
    const uint64_t* changes = nrn_vector_change_counter();
    ok &= check(changes != nullptr, "counter pointer is non-null");

    nrn_hoc_call(
        "objref v1, v2, v3\n"
        "v1 = new Vector(5)\n"
        "v2 = new Vector(4)\n"
        "v2.fill(2.0)\n");

    // In-place element reads/writes do not change size or backing buffer.
    uint64_t c = *changes;
    nrn_hoc_call("v1.x[0] = 1.5\nv1.fill(3.25)\n");
    ok &= check(*changes == c, "in-place element writes do not bump counter");

    // resize
    c = *changes;
    nrn_hoc_call("v1.resize(12)\n");
    ok &= check(*changes > c, "resize bumps counter");

    // push_back via scalar append
    c = *changes;
    nrn_hoc_call("v1.append(4.5)\n");
    ok &= check(*changes > c, "scalar append (push_back) bumps counter");

    // vector append (vec().insert)
    c = *changes;
    nrn_hoc_call("v1.append(v2)\n");
    ok &= check(*changes > c, "vector append (insert) bumps counter");

    // insrt (scalar and vector)
    c = *changes;
    nrn_hoc_call("v1.insrt(2, 9.0)\n");
    ok &= check(*changes > c, "insrt scalar bumps counter");

    c = *changes;
    nrn_hoc_call("v1.insrt(1, v2)\n");
    ok &= check(*changes > c, "insrt vector bumps counter");

    // remove
    c = *changes;
    nrn_hoc_call("v1.remove(0, 2)\n");
    ok &= check(*changes > c, "remove bumps counter");

    // buffer_size (reserve)
    c = *changes;
    nrn_hoc_call("v1.buffer_size(256)\n");
    ok &= check(*changes > c, "buffer_size bumps counter");

    // resample (uses ans->vec().swap(temp->vec()))
    nrn_hoc_call("v3 = new Vector(8)\nv3.indgen()\n");
    c = *changes;
    nrn_hoc_call("v1.resample(v3, 0.5)\n");
    ok &= check(*changes > c, "resample (swap) bumps counter");

    // psth (uses ans->vec().swap(temp->vec()))
    nrn_hoc_call("v3.resize(10)\nv3.fill(1.0)\n");
    c = *changes;
    nrn_hoc_call("v1.psth(v3, 1, 1, 2)\n");
    ok &= check(*changes > c, "psth (swap) bumps counter");

    // clear
    c = *changes;
    nrn_hoc_call("v1.clear()\n");
    ok &= check(*changes > c, "clear bumps counter");

    // PlayRecord (Vector.record)
    nrn_hoc_call(
        "create soma\n"
        "access soma\n"
        "objref vrec, trec\n"
        "vrec = new Vector()\n"
        "trec = new Vector()\n"
        "vrec.record(&soma.v(0.5))\n"
        "trec.record(&t)\n");
    c = *changes;
    nrn_hoc_call("finitialize(-65)\nfadvance()\nfadvance()\n");
    ok &= check(*changes > c, "Vector.record during finitialize/fadvance bumps counter");

    // NetCon.record
    nrn_hoc_call(
        "objref ns, nc, spk, nil\n"
        "ns = new NetStim()\n"
        "ns.start = 0.05\n"
        "ns.number = 2\n"
        "ns.interval = 0.05\n"
        "spk = new Vector()\n"
        "nc = new NetCon(ns, nil)\n"
        "nc.record(spk)\n"
        "finitialize(-65)\n");
    c = *changes;
    nrn_hoc_call("for i = 0, 10 { fadvance() }\n");
    ok &= check(*changes > c, "NetCon.record spike push_back bumps counter");

    // Destructor (~IvocVect)
    nrn_hoc_call("objref vdel\nvdel = new Vector(16)\n");
    c = *changes;
    nrn_hoc_call("vdel = nil\n");
    ok &= check(*changes > c, "Vector destruction (~IvocVect) bumps counter");

    ok &= check(nrn_vector_change_counter() == changes, "counter address stays stable");
    return ok ? 0 : 1;
}

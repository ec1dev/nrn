// NOTE: this assumes neuronapi.h is on your CPLUS_INCLUDE_PATH
// Tests nrn_data_change_counter, nrn_rangevar_ptr_or_null,
// nrn_rangevar_get_all, and nrn_rangevar_set_all.
#include "neuronapi.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

using std::cerr;
using std::endl;

extern "C" void _ptrtest_reg();
extern "C" void modl_reg() {
    _ptrtest_reg();
}

static bool check(bool cond, const char* msg) {
    if (!cond) {
        cerr << "FAIL: " << msg << endl;
    }
    return cond;
}

int main(void) {
    static std::array<const char*, 4> argv = {"data_change_counter",
                                              "-nogui",
                                              "-nopython",
                                              nullptr};
    nrn_init(3, argv.data());

    bool ok = true;
    const uint64_t* data_changes = nrn_data_change_counter();
    const size_t* sec_changes = nrn_section_change_counter();
    ok &= check(data_changes != nullptr, "data counter pointer is non-null");
    ok &= check(sec_changes != nullptr, "section counter pointer is non-null");

    Section* soma = nrn_section_new("soma");
    nrn_nseg_set(soma, 3);
    nrn_mechanism_insert(soma, nrn_symbol("hh"));
    nrn_mechanism_insert(soma, nrn_symbol("extracellular"));
    nrn_mechanism_insert(soma, nrn_symbol("ptrtest"));

    Symbol* v = nrn_symbol("v");
    Symbol* diam = nrn_symbol("diam");
    Symbol* gnabar = nrn_symbol("gnabar_hh");
    Symbol* xg = nrn_symbol("xg");
    Symbol* vext = nrn_symbol("vext");
    Symbol* e_ext = nrn_symbol("e_extracellular");
    Symbol* imem = nrn_symbol("i_membrane_");
    Symbol* src_ptr = nrn_symbol("src_ptrtest");
    Symbol* out_ptr = nrn_symbol("out_ptrtest");

    // 1. nrn_rangevar_ptr_or_null: valid interior SoA pointers.
    uint64_t dc = *data_changes;
    double* pv = nrn_rangevar_ptr_or_null(v, soma, 0.5);
    double* pg = nrn_rangevar_ptr_or_null(gnabar, soma, 0.5);
    double* po = nrn_rangevar_ptr_or_null(out_ptr, soma, 0.5);
    ok &= check(pv != nullptr, "v interior ptr non-null");
    ok &= check(pg != nullptr, "gnabar_hh interior ptr non-null");
    ok &= check(po != nullptr, "out_ptrtest interior ptr non-null");
    *pv = -62.25;
    *pg = 0.234;
    ok &= check(nrn_rangevar_get(v, soma, 0.5) == -62.25, "direct write to v ptr visible");
    ok &= check(nrn_rangevar_get(gnabar, soma, 0.5) == 0.234, "direct write to gnabar ptr visible");
    ok &= check(*data_changes == dc, "plain pointer reads/writes do not bump data counter");

    // 2. nrn_rangevar_ptr_or_null: ineligible targets return nullptr.
    ok &= check(nrn_rangevar_ptr_or_null(v, soma, 0.0) == nullptr, "v(0) returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(v, soma, 1.0) == nullptr, "v(1) returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(v, soma, -0.1) == nullptr, "v(-0.1) returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(v, soma, 1.1) == nullptr, "v(1.1) returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(v, soma, std::nan("")) == nullptr, "v(NaN) returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(diam, soma, 0.5) == nullptr, "MORPHOLOGY returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(xg, soma, 0.5) == nullptr, "EXTRACELL array returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(vext, soma, 0.5) == nullptr, "vext returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(e_ext, soma, 0.5) == nullptr, "EXTRACELL scalar returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(imem, soma, 0.5) == nullptr, "IMEMFAST returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(src_ptr, soma, 0.5) == nullptr,
                "unset POINTER returns nullptr");
    // Wire src_ptrtest across all interior segments so finitialize() does not dereference null,
    // and verify that a set POINTER still returns nullptr.
    char ptr_err[256]{};
    for (double x: {1.0 / 6.0, 0.5, 5.0 / 6.0}) {
        nrn_rangevar_push(v, soma, x);
        ok &= check(nrn_setpointer_pop(src_ptr, soma, x, ptr_err, sizeof(ptr_err)) == 0,
                    "setpointer for ptrtest");
    }
    ok &= check(nrn_rangevar_ptr_or_null(src_ptr, soma, 0.5) == nullptr,
                "set POINTER still returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(nrn_symbol("hh"), soma, 0.5) == nullptr, "non-rangevar returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(nullptr, soma, 0.5) == nullptr, "null sym returns nullptr");
    ok &= check(nrn_rangevar_ptr_or_null(v, nullptr, 0.5) == nullptr, "null sec returns nullptr");

    Section* bare = nrn_section_new("bare");
    ok &= check(nrn_rangevar_ptr_or_null(gnabar, bare, 0.5) == nullptr, "uninserted mech returns nullptr");

    // 3. Point process creation x200 triggers SoA growth and bumps data counter.
    dc = *data_changes;
    nrn_section_push(soma);
    nrn_hoc_call(
        "objref pps[200]\n"
        "{ for i = 0, 199 { pps[i] = new ExpSyn(0.5) } }\n");
    nrn_section_pop();
    ok &= check(*data_changes > dc, "creating 200 point processes bumps data counter");

    // 4. uninsert triggers SoA erase and bumps data counter.
    nrn_hoc_call("create u1, u2\nu1 { insert hh }\nu2 { insert hh }\n");
    dc = *data_changes;
    nrn_hoc_call("u1 { uninsert hh }\n");
    ok &= check(*data_changes > dc, "uninsert hh bumps data counter");

    // 5. finitialize permutation bumps data counter when SoA rows are reordered.
    nrn_hoc_call(
        "create p1, p2, p3\n"
        "p3 { nseg = 3 insert hh }\n"
        "p1 { nseg = 3 insert hh }\n"
        "p2 { nseg = 3 insert hh }\n"
        "connect p2(0), p1(1)\n"
        "connect p3(0), p2(1)\n");
    dc = *data_changes;
    nrn_hoc_call("finitialize(-65)\n");
    ok &= check(*data_changes > dc, "finitialize permutation bumps data counter");

    // 6. Optional field activation (use_fast_imem) bumps data counter via field_data::set_active.
    nrn_hoc_call("objref cv\ncv = new CVode()\n");
    dc = *data_changes;
    nrn_hoc_call("cv.use_fast_imem(1)\n");
    ok &= check(*data_changes > dc, "use_fast_imem(1) bumps data counter");
    dc = *data_changes;
    nrn_hoc_call("cv.use_fast_imem(0)\n");
    ok &= check(*data_changes > dc, "use_fast_imem(0) bumps data counter");

    // 7. nseg change bumps both section and data counters (post-mutation).
    size_t sc = *sec_changes;
    dc = *data_changes;
    nrn_nseg_set(bare, 5);
    // Twice: as the change starts, and once the new nodes are set up.
    ok &= check(*sec_changes == sc + 2, "nseg change bumps section counter twice");
    ok &= check(*data_changes > dc, "nseg change bumps data counter");
    ok &= check(nrn_nseg_get(bare) == 5, "nseg updated before/at counter bump");

    // 8. sec_free bumps both section and data counters (post-mutation).
    nrn_section_ref(bare);
    sc = *sec_changes;
    dc = *data_changes;
    nrn_section_push(bare);
    nrn_hoc_call("{ delete_section() }\n");
    nrn_section_pop();
    ok &= check(*sec_changes == sc + 1, "sec_free bumps section counter once");
    ok &= check(*data_changes > dc, "sec_free bumps data counter");
    ok &= check(!nrn_section_is_active(bare), "deleted section is inactive");
    ok &= check(nrn_rangevar_ptr_or_null(v, bare, 0.5) == nullptr, "deleted section ptr is nullptr");
    nrn_section_unref(bare);

    // 9. nrn_rangevar_set_all & nrn_rangevar_get_all.
    char err[256]{};
    std::array<double, 3> out{};
    ok &= check(nrn_rangevar_set_all(gnabar, soma, 0.345, err, sizeof(err)) == 0,
                "set_all gnabar_hh succeeds");
    ok &= check(nrn_rangevar_get_all(gnabar, soma, out.data(), 3) == 0,
                "get_all gnabar_hh succeeds");
    ok &= check(out[0] == 0.345 && out[1] == 0.345 && out[2] == 0.345,
                "get_all reads broadcast gnabar_hh values");

    ok &= check(nrn_rangevar_set_all(v, soma, -71.5, err, sizeof(err)) == 0,
                "set_all v succeeds");
    nrn_rangevar_set(v, soma, 1.0 / 6.0, -70.0);
    nrn_rangevar_set(v, soma, 0.5, -71.0);
    nrn_rangevar_set(v, soma, 5.0 / 6.0, -72.0);
    ok &= check(nrn_rangevar_get_all(v, soma, out.data(), 3) == 0, "get_all v succeeds");
    ok &= check(out[0] == -70.0 && out[1] == -71.0 && out[2] == -72.0, "get_all v exact order");

    // MORPHOLOGY get_all after pt3dadd and set_all diam.
    nrn_hoc_call(
        "create rod\n"
        "access rod\n"
        "rod { nseg = 2 pt3dadd(0, 0, 0, 10) pt3dadd(100, 0, 0, 20) }\n");
    Section* rod = nrn_cas();
    std::array<double, 2> diams{};
    ok &= check(nrn_rangevar_get_all(diam, rod, diams.data(), 2) == 0, "get_all diam after pt3dadd");
    ok &= check(diams[0] == nrn_segment_diam_get(rod, 0.25) &&
                    diams[1] == nrn_segment_diam_get(rod, 0.75) && diams[0] < diams[1],
                "get_all diam matches pt3d-derived segment diams");
    ok &= check(nrn_rangevar_set_all(diam, rod, 7.5, err, sizeof(err)) == 0, "set_all diam succeeds");
    ok &= check(nrn_rangevar_get_all(diam, rod, diams.data(), 2) == 0 && diams[0] == 7.5 &&
                    diams[1] == 7.5,
                "get_all diam sees broadcast diam");

    // Error cases for get_all and set_all.
    ok &= check(nrn_rangevar_get_all(v, soma, out.data(), 2) != 0, "get_all rejects wrong n");
    ok &= check(nrn_rangevar_get_all(v, soma, nullptr, 3) != 0, "get_all rejects null out");
    ok &= check(nrn_rangevar_get_all(xg, soma, out.data(), 3) != 0, "get_all rejects EXTRACELL/array");
    ok &= check(nrn_rangevar_get_all(src_ptr, soma, out.data(), 3) != 0, "get_all rejects POINTER");
    ok &= check(nrn_rangevar_get_all(gnabar, rod, out.data(), 2) != 0, "get_all rejects uninserted");

    ok &= check(nrn_rangevar_set_all(gnabar, rod, 0.1, err, sizeof(err)) != 0 &&
                    std::strstr(err, "not inserted") != nullptr,
                "set_all reports uninserted mechanism");
    ok &= check(nrn_rangevar_set_all(xg, soma, 1.0, err, sizeof(err)) != 0 &&
                    std::strstr(err, "array") != nullptr,
                "set_all rejects array variable");
    ok &= check(nrn_rangevar_set_all(src_ptr, soma, 1.0, err, sizeof(err)) != 0 &&
                    std::strstr(err, "POINTER") != nullptr,
                "set_all rejects POINTER");
    ok &= check(nrn_rangevar_set_all(imem, soma, 0.0, err, sizeof(err)) != 0 &&
                    std::strstr(err, "use_fast_imem") != nullptr,
                "set_all rejects i_membrane_ when fast_imem disabled");

    ok &= check(nrn_data_change_counter() == data_changes, "data counter address stays stable");
    return ok ? 0 : 1;
}

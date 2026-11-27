#pragma once

enum lk_prepare_gate_reason {
    LK_GATE_OK = 0,
    LK_GATE_GIC_FAILED,
    LK_GATE_PSCI_OWNERSHIP_FAILED,
    LK_GATE_WDT_OWNERSHIP_FAILED,
    LK_GATE_PREPARE_FAILED,
    LK_GATE_NOT_READY
};

struct lk_prepare_gate {
    int gic_status;
    int psci_status;
    int wdt_status;
    int prepare_status;
    int ready;
};

/* PASS requires every required platform gate to be 0, prepare_status == 0 and
 * ready != 0.  Returns 1 for PASS, 0 for BLOCKED and stores the first reason. */
static inline int lk_prepare_gate_eval(const struct lk_prepare_gate *gate, int *reason)
{
    if (!gate) { if (reason) *reason = LK_GATE_PREPARE_FAILED; return 0; }
    if (gate->gic_status) { if (reason) *reason = LK_GATE_GIC_FAILED; return 0; }
    if (gate->psci_status) { if (reason) *reason = LK_GATE_PSCI_OWNERSHIP_FAILED; return 0; }
    if (gate->wdt_status) { if (reason) *reason = LK_GATE_WDT_OWNERSHIP_FAILED; return 0; }
    if (gate->prepare_status) { if (reason) *reason = LK_GATE_PREPARE_FAILED; return 0; }
    if (!gate->ready) { if (reason) *reason = LK_GATE_NOT_READY; return 0; }
    if (reason) *reason = LK_GATE_OK;
    return 1;
}

static inline const char *lk_prepare_gate_text(int reason)
{
    switch (reason) {
    case LK_GATE_GIC_FAILED: return "GIC runtime resources failed";
    case LK_GATE_PSCI_OWNERSHIP_FAILED: return "PSCI secondary ownership not OFF";
    case LK_GATE_WDT_OWNERSHIP_FAILED: return "WDT ownership handoff failed";
    case LK_GATE_PREPARE_FAILED: return "XNU prepare failed";
    case LK_GATE_NOT_READY: return "XNU prepare not ready";
    default: return "platform gate failed";
    }
}

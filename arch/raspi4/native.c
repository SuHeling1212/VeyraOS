// Virel's native ABI is deliberately code-only. A read-only boot handoff
// contains checked board facts, not callbacks or privileged device handles.
typedef unsigned long U;
U virel_u64_1_piInfo(U index) {
    return index<14?*(volatile U *)(0x45300000UL+8*index):0;
}
// The shared Registry has interfaces for the wall clock and VKM directory.
// This bring-up target publishes neither capability; return unavailable.
U virel_u64_0_clockSeconds(void) { return 0; }
U virel_u64_1_modulePages(U index) { (void)index;return 0; }
U virel_u64_2_moduleSet(U slot,U flag) { (void)slot;(void)flag;return 0; }
U virel_u64_2_moduleInfo(U slot,U field) { (void)slot;(void)field;return 0; }

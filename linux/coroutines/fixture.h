// Adapt the original synthetic callback test's register names to the Linux port.
#include "xbe_trial_coroutines.cpp"
static X86Context* uc_regs;
static uint8_t* uc_base;
#define MEM8(a) uc_base[uint32_t(a)]
#define MEM32(a) (*reinterpret_cast<x86_u32u*>(uc_base + uint32_t(a)))
#define PUSH32(sp,v) do { (sp) -= 4; MEM32(sp) = (v); } while (0)
#define g_eax uc_regs->eax
#define g_ecx uc_regs->ecx
#define g_esp uc_regs->esp
#define g_esi uc_regs->esi

#include "i8086.h"

enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { STOP_AT = 0xFFFF, LIMIT = 2000000 };

static uint8_t read8(Cpu *c, uint16_t a) { return c->mem[a]; }
static uint16_t read16(Cpu *c, uint16_t a) { return (uint16_t)(c->mem[a] | c->mem[(uint16_t)(a + 1)] << 8); }
static void write16(Cpu *c, uint16_t a, uint16_t v) { c->mem[a] = (uint8_t)v; c->mem[(uint16_t)(a + 1)] = (uint8_t)(v >> 8); }
static uint8_t fetch8(Cpu *c) { return c->mem[c->ip++]; }
static uint16_t fetch16(Cpu *c) { const uint16_t v = read16(c, c->ip); c->ip = (uint16_t)(c->ip + 2); return v; }
static void push(Cpu *c, uint16_t v) { c->r[SP] = (uint16_t)(c->r[SP] - 2); write16(c, c->r[SP], v); }
static uint16_t pop(Cpu *c) { const uint16_t v = read16(c, c->r[SP]); c->r[SP] = (uint16_t)(c->r[SP] + 2); return v; }

static int reg_get(Cpu *c, int n, bool wide) {
  if (wide) return c->r[n];
  return n < 4 ? c->r[n] & 0xFF : c->r[n - 4] >> 8;
}
static void reg_set(Cpu *c, int n, bool wide, int v) {
  if (wide) c->r[n] = (uint16_t)v;
  else if (n < 4) c->r[n] = (uint16_t)((c->r[n] & 0xFF00) | (v & 0xFF));
  else c->r[n - 4] = (uint16_t)((c->r[n - 4] & 0x00FF) | (v & 0xFF) << 8);
}

typedef struct { bool memory; int reg, rm; uint16_t address; } Operand;

static Operand modrm(Cpu *c) {
  const int byte = fetch8(c), mod = byte >> 6, rm = byte & 7;
  Operand o = { mod != 3, (byte >> 3) & 7, rm, 0 };
  if (mod == 3) return o;
  int a = 0;
  switch (rm) {
    case 0: a = c->r[BX] + c->r[SI]; break;
    case 1: a = c->r[BX] + c->r[DI]; break;
    case 2: a = c->r[BP] + c->r[SI]; break;
    case 3: a = c->r[BP] + c->r[DI]; break;
    case 4: a = c->r[SI]; break;
    case 5: a = c->r[DI]; break;
    case 6: a = mod ? c->r[BP] : fetch16(c); break;
    default: a = c->r[BX]; break;
  }
  if (mod == 1) a += (int8_t)fetch8(c);
  if (mod == 2) a += fetch16(c);
  o.address = (uint16_t)a;
  return o;
}
static int rm_get(Cpu *c, Operand o, bool wide) {
  if (!o.memory) return reg_get(c, o.rm, wide);
  return wide ? read16(c, o.address) : read8(c, o.address);
}
static void rm_set(Cpu *c, Operand o, bool wide, int v) {
  if (!o.memory) reg_set(c, o.rm, wide, v);
  else if (wide) write16(c, o.address, (uint16_t)v);
  else c->mem[o.address] = (uint8_t)v;
}

static bool parity(int v) { v &= 0xFF; v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }
static void result_flags(Cpu *c, int v, bool wide) {
  c->zf = !(v & (wide ? 0xFFFF : 0xFF));
  c->sf = v & (wide ? 0x8000 : 0x80);
  c->pf = parity(v);
}

// ADD OR ADC SBB AND SUB XOR CMP, in the processor's order.
static int alu(Cpu *c, int op, int a, int b, bool wide) {
  const int top = wide ? 0x8000 : 0x80, mask = wide ? 0xFFFF : 0xFF;
  int v;
  switch (op) {
    case 0: case 2: {
      v = a + b + (op == 2 && c->cf);
      c->of = (~(a ^ b) & (a ^ v) & top) != 0;
      c->af = (a ^ b ^ v) & 0x10;
      c->cf = v > mask;
      break;
    }
    case 3: case 5: case 7: {
      v = a - b - (op == 3 && c->cf);
      c->of = ((a ^ b) & (a ^ v) & top) != 0;
      c->af = (a ^ b ^ v) & 0x10;
      c->cf = v < 0;
      break;
    }
    default:
      v = op == 1 ? a | b : op == 4 ? a & b : a ^ b;
      c->cf = c->of = c->af = false;
  }
  result_flags(c, v, wide);
  return v & mask;
}

static int step_by_one(Cpu *c, int a, int delta, bool wide) { // INC and DEC keep the carry
  const bool carry = c->cf;
  const int v = alu(c, delta > 0 ? 0 : 5, a, 1, wide);
  c->cf = carry;
  return v;
}

static int shift(Cpu *c, int op, int v, int count, bool wide) {
  const int bits = wide ? 16 : 8, top = 1 << (bits - 1), mask = (1 << bits) - 1;
  count &= 31;
  if (!count) return v;
  for (int i = 0; i < count; i++) {
    const bool high = v & top, low = v & 1;
    switch (op) {
      case 0: v = (v << 1 | high) & mask; c->cf = high; break;          // ROL
      case 1: v = v >> 1 | (low ? top : 0); c->cf = low; break;         // ROR
      case 2: v = (v << 1 | c->cf) & mask; c->cf = high; break;         // RCL
      case 3: v = v >> 1 | (c->cf ? top : 0); c->cf = low; break;       // RCR
      case 5: v >>= 1; c->cf = low; break;                              // SHR
      case 7: v = v >> 1 | (high ? top : 0); c->cf = low; break;        // SAR
      default: v = (v << 1) & mask; c->cf = high; break;                // SHL
    }
  }
  const bool left = op == 0 || op == 2 || op == 4 || op == 6;
  c->of = left ? ((v & top) != 0) != c->cf : ((v & top) != 0) != ((v & (top >> 1)) != 0);
  if (op >= 4) result_flags(c, v, wide);
  return v;
}

static uint16_t flags_get(const Cpu *c) {
  return (uint16_t)(2 | c->cf | c->pf << 2 | c->af << 4 | c->zf << 6 | c->sf << 7 | c->intf << 9
    | c->df << 10 | c->of << 11);
}
static void flags_set(Cpu *c, int f) {
  c->cf = f & 1; c->pf = f & 4; c->af = f & 16; c->zf = f & 64; c->sf = f & 128;
  c->intf = f & 512; c->df = f & 1024; c->of = f & 2048;
}

static bool condition(const Cpu *c, int n) {
  bool v;
  switch (n >> 1) {
    case 0: v = c->of; break;
    case 1: v = c->cf; break;
    case 2: v = c->zf; break;
    case 3: v = c->cf || c->zf; break;
    case 4: v = c->sf; break;
    case 5: v = c->pf; break;
    case 6: v = c->sf != c->of; break;
    default: v = c->zf || c->sf != c->of; break;
  }
  return n & 1 ? !v : v;
}

static void string_op(Cpu *c, int op, bool wide) {
  const int step = (c->df ? -1 : 1) * (wide ? 2 : 1);
  const bool from = op != 0xAA && op != 0xAE, to = op != 0xAC;
  const int value = from ? (wide ? read16(c, c->r[SI]) : read8(c, c->r[SI])) : reg_get(c, AX, wide);
  const int other = wide ? read16(c, c->r[DI]) : read8(c, c->r[DI]);
  switch (op) {
    case 0xA4: case 0xAA:
      if (wide) write16(c, c->r[DI], (uint16_t)value); else c->mem[c->r[DI]] = (uint8_t)value;
      break;
    case 0xAC: reg_set(c, AX, wide, value); break;
    default: alu(c, 7, value, other, wide); break; // CMPS, SCAS
  }
  if (from) c->r[SI] = (uint16_t)(c->r[SI] + step);
  if (to) c->r[DI] = (uint16_t)(c->r[DI] + step);
}

static bool step(Cpu *c, int repeat, bool *done) {
  const int op = fetch8(c);
  const bool wide = op & 1;
  if (op < 0x40 && (op & 7) < 6) {
    const int what = op >> 3;
    if ((op & 7) < 4) {
      const Operand o = modrm(c);
      const bool to_reg = op & 2;
      const int a = to_reg ? reg_get(c, o.reg, wide) : rm_get(c, o, wide);
      const int b = to_reg ? rm_get(c, o, wide) : reg_get(c, o.reg, wide);
      const int v = alu(c, what, a, b, wide);
      if (what != 7) { if (to_reg) reg_set(c, o.reg, wide, v); else rm_set(c, o, wide, v); }
    } else {
      const int v = alu(c, what, reg_get(c, AX, wide), wide ? fetch16(c) : fetch8(c), wide);
      if (what != 7) reg_set(c, AX, wide, v);
    }
    return true;
  }
  if (op >= 0x40 && op < 0x50) { c->r[op & 7] = (uint16_t)step_by_one(c, c->r[op & 7], op < 0x48 ? 1 : -1, true); return true; }
  if (op >= 0x50 && op < 0x58) { push(c, c->r[op & 7]); return true; }
  if (op >= 0x58 && op < 0x60) { c->r[op & 7] = pop(c); return true; }
  if (op >= 0x70 && op < 0x80) { const int8_t d = (int8_t)fetch8(c); if (condition(c, op & 15)) c->ip = (uint16_t)(c->ip + d); return true; }
  if (op >= 0x91 && op < 0x98) { const uint16_t t = c->r[AX]; c->r[AX] = c->r[op & 7]; c->r[op & 7] = t; return true; }
  if (op >= 0xB0 && op < 0xC0) { const bool w = op >= 0xB8; reg_set(c, op & 7, w, w ? fetch16(c) : fetch8(c)); return true; }

  switch (op) {
    // Segments: there is only one.
    case 0x06: case 0x0E: case 0x16: case 0x1E: push(c, 0); return true;
    case 0x07: case 0x17: case 0x1F: pop(c); return true;
    case 0x26: case 0x2E: case 0x36: case 0x3E: return step(c, repeat, done);
    case 0x8C: { const Operand o = modrm(c); rm_set(c, o, true, 0); return true; }
    case 0x8E: modrm(c); return true;

    case 0x80: case 0x81: case 0x82: case 0x83: {
      const Operand o = modrm(c);
      const bool w = op == 0x81 || op == 0x83;
      const int a = rm_get(c, o, w);
      const int b = op == 0x81 ? fetch16(c) : op == 0x83 ? (uint16_t)(int8_t)fetch8(c) : fetch8(c);
      const int v = alu(c, o.reg, a, b, w);
      if (o.reg != 7) rm_set(c, o, w, v);
      return true;
    }
    case 0x84: case 0x85: { const Operand o = modrm(c); alu(c, 4, rm_get(c, o, wide), reg_get(c, o.reg, wide), wide); return true; }
    case 0x86: case 0x87: {
      const Operand o = modrm(c);
      const int a = rm_get(c, o, wide);
      rm_set(c, o, wide, reg_get(c, o.reg, wide));
      reg_set(c, o.reg, wide, a);
      return true;
    }
    case 0x88: case 0x89: { const Operand o = modrm(c); rm_set(c, o, wide, reg_get(c, o.reg, wide)); return true; }
    case 0x8A: case 0x8B: { const Operand o = modrm(c); reg_set(c, o.reg, wide, rm_get(c, o, wide)); return true; }
    case 0x8D: { const Operand o = modrm(c); c->r[o.reg] = o.address; return true; }
    case 0x8F: { const Operand o = modrm(c); rm_set(c, o, true, pop(c)); return true; }
    case 0x90: return true;
    case 0x98: c->r[AX] = (uint16_t)(int8_t)(c->r[AX] & 0xFF); return true;
    case 0x99: c->r[DX] = c->r[AX] & 0x8000 ? 0xFFFF : 0; return true;
    case 0x9C: push(c, flags_get(c)); return true;
    case 0x9D: flags_set(c, pop(c)); return true;
    case 0x9E: flags_set(c, (flags_get(c) & 0xFF00) | (c->r[AX] >> 8)); return true;
    case 0x9F: reg_set(c, 4, false, flags_get(c)); return true;
    case 0xA0: case 0xA1: { const uint16_t a = fetch16(c); reg_set(c, AX, wide, wide ? read16(c, a) : read8(c, a)); return true; }
    case 0xA2: case 0xA3: {
      const uint16_t a = fetch16(c);
      if (wide) write16(c, a, c->r[AX]); else c->mem[a] = (uint8_t)c->r[AX];
      return true;
    }
    case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF: {
      const int kind = op & 0xFE;
      if (!repeat) { string_op(c, kind, wide); return true; }
      while (c->r[CX]) {
        string_op(c, kind, wide);
        c->r[CX]--;
        if ((kind == 0xA6 || kind == 0xAE) && c->zf != (repeat == 0xF3)) break;
      }
      return true;
    }
    case 0xA8: case 0xA9: alu(c, 4, reg_get(c, AX, wide), wide ? fetch16(c) : fetch8(c), wide); return true;
    case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
      const Operand o = modrm(c);
      const int count = op < 0xD0 ? fetch8(c) : op < 0xD2 ? 1 : c->r[CX] & 0xFF;
      rm_set(c, o, wide, shift(c, o.reg, rm_get(c, o, wide), count, wide));
      return true;
    }
    case 0xC2: { const uint16_t n = fetch16(c); c->ip = pop(c); c->r[SP] = (uint16_t)(c->r[SP] + n); return true; }
    case 0xC3: c->ip = pop(c); return true;
    case 0xC6: case 0xC7: { const Operand o = modrm(c); rm_set(c, o, wide, wide ? fetch16(c) : fetch8(c)); return true; }
    case 0xCB: {
      c->ip = pop(c);
      if (pop(c) == STOP_AT) *done = true;
      return true;
    }
    case 0xE0: case 0xE1: case 0xE2: case 0xE3: {
      const int8_t d = (int8_t)fetch8(c);
      if (op != 0xE3) c->r[CX]--;
      const bool go = op == 0xE3 ? !c->r[CX]
        : c->r[CX] && (op == 0xE2 || (op == 0xE1 ? c->zf : !c->zf));
      if (go) c->ip = (uint16_t)(c->ip + d);
      return true;
    }
    case 0xE4: case 0xE5: case 0xEC: case 0xED: {
      const int port = op < 0xEC ? fetch8(c) : c->r[DX];
      reg_set(c, AX, false, c->in(c->context, port));
      return true;
    }
    case 0xE6: case 0xE7: case 0xEE: case 0xEF: {
      const int port = op < 0xEC ? fetch8(c) : c->r[DX];
      c->out(c->context, port, (uint8_t)c->r[AX]);
      if (wide) c->out(c->context, port + 1, (uint8_t)(c->r[AX] >> 8));
      return true;
    }
    case 0xE8: { const uint16_t d = fetch16(c); push(c, c->ip); c->ip = (uint16_t)(c->ip + d); return true; }
    case 0xE9: { const uint16_t d = fetch16(c); c->ip = (uint16_t)(c->ip + d); return true; }
    case 0xEB: { const int8_t d = (int8_t)fetch8(c); c->ip = (uint16_t)(c->ip + d); return true; }
    case 0xF0: return true;
    case 0xF2: case 0xF3: return step(c, op, done);
    case 0xF5: c->cf = !c->cf; return true;
    case 0xF6: case 0xF7: {
      const Operand o = modrm(c);
      const int v = rm_get(c, o, wide);
      switch (o.reg) {
        case 0: case 1: alu(c, 4, v, wide ? fetch16(c) : fetch8(c), wide); break;
        case 2: rm_set(c, o, wide, ~v); break;
        case 3: rm_set(c, o, wide, alu(c, 5, 0, v, wide)); break;
        case 4: case 5: {
          const bool sign = o.reg == 5;
          const int a = reg_get(c, AX, wide);
          const uint32_t p = sign
            ? (uint32_t)((wide ? (int16_t)a : (int8_t)a) * (wide ? (int16_t)v : (int8_t)v))
            : (uint32_t)a * (uint32_t)v;
          c->r[AX] = (uint16_t)p;
          if (wide) c->r[DX] = (uint16_t)(p >> 16);
          c->cf = c->of = wide ? c->r[DX] != 0 : (p & 0xFF00) != 0;
          break;
        }
        default: {
          if (o.reg != 6 || !v) return false;
          const uint32_t n = wide ? (uint32_t)c->r[DX] << 16 | c->r[AX] : c->r[AX];
          const uint32_t q = n / (uint32_t)v, rest = n % (uint32_t)v;
          if (q > (wide ? 0xFFFFu : 0xFFu)) return false;
          if (wide) c->r[AX] = (uint16_t)q, c->r[DX] = (uint16_t)rest;
          else c->r[AX] = (uint16_t)(rest << 8 | q);
        }
      }
      return true;
    }
    case 0xF8: c->cf = false; return true;
    case 0xF9: c->cf = true; return true;
    case 0xFA: c->intf = false; return true;
    case 0xFB: c->intf = true; return true;
    case 0xFC: c->df = false; return true;
    case 0xFD: c->df = true; return true;
    case 0xFE: case 0xFF: {
      const Operand o = modrm(c);
      if (o.reg < 2) { rm_set(c, o, wide, step_by_one(c, rm_get(c, o, wide), o.reg ? -1 : 1, wide)); return true; }
      if (!wide) return false;
      const uint16_t v = (uint16_t)rm_get(c, o, true);
      if (o.reg == 2) { push(c, c->ip); c->ip = v; return true; }
      if (o.reg == 4) { c->ip = v; return true; }
      if (o.reg == 6) { push(c, v); return true; }
      return false;
    }
    default: return false;
  }
}

bool cpu_call(Cpu *c, uint16_t entry) {
  c->r[SP] = 0xFFF0;
  push(c, STOP_AT);
  push(c, 0);
  c->ip = entry;
  bool done = false;
  for (int i = 0; i < LIMIT && !done; i++) if (!step(c, 0, &done)) return false;
  return done;
}

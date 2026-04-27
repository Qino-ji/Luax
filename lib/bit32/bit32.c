/*
** lbit32lib.c
** Bit32 Extended Bitwise Operations Library
** Based on Lua 5.3+ bit32 library pattern
*/

#include <limits.h>
#include <stdint.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


/* Max bits for operations */
#define MAX_BITS	32

/* Helper macros */
#define pushunsigned(L, n)	lua_pushinteger(L, (lua_Integer)(n))
#define checkunsigned(L, i)	((lua_Unsigned)luaL_checkinteger(L, i))


/* bit32.band(...) - bitwise AND of all arguments */
static int bit32_band(lua_State *L) {
  int n = lua_gettop(L);
  lua_Unsigned w = ~0u;
  for (int i = 1; i <= n; i++)
    w &= checkunsigned(L, i);
  pushunsigned(L, w);
  return 1;
}


/* bit32.bor(...) - bitwise OR of all arguments */
static int bit32_bor(lua_State *L) {
  int n = lua_gettop(L);
  lua_Unsigned w = 0;
  for (int i = 1; i <= n; i++)
    w |= checkunsigned(L, i);
  pushunsigned(L, w);
  return 1;
}


/* bit32.bxor(...) - bitwise XOR of all arguments */
static int bit32_bxor(lua_State *L) {
  int n = lua_gettop(L);
  lua_Unsigned w = 0;
  for (int i = 1; i <= n; i++)
    w ^= checkunsigned(L, i);
  pushunsigned(L, w);
  return 1;
}


/* bit32.bnot(n) - bitwise NOT */
static int bit32_bnot(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  pushunsigned(L, ~n);
  return 1;
}


/* bit32.lshift(n, disp) - left shift */
static int bit32_lshift(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  if (disp < 0) {  /* negative shift is right shift */
    disp = -disp;
    if ((lua_Unsigned)disp >= MAX_BITS) n = 0;
    else n >>= disp;
  }
  else {
    if ((lua_Unsigned)disp >= MAX_BITS) n = 0;
    else n <<= disp;
  }
  pushunsigned(L, n);
  return 1;
}


/* bit32.rshift(n, disp) - right shift (logical) */
static int bit32_rshift(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  if (disp < 0) {  /* negative shift is left shift */
    disp = -disp;
    if ((lua_Unsigned)disp >= MAX_BITS) n = 0;
    else n <<= disp;
  }
  else {
    if ((lua_Unsigned)disp >= MAX_BITS) n = 0;
    else n >>= disp;
  }
  pushunsigned(L, n);
  return 1;
}


/* bit32.arshift(n, disp) - right shift (arithmetic) */
static int bit32_arshift(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  if (disp < 0) {  /* negative shift is left shift */
    disp = -disp;
    if ((lua_Unsigned)disp >= MAX_BITS) n = 0;
    else n <<= disp;
  }
  else {
    if ((lua_Unsigned)disp >= MAX_BITS) n = (n & (1u << 31)) ? ~0u : 0;
    else {
      if (n & (1u << (MAX_BITS - 1)))  /* sign bit */
        n = (n >> disp) | (~0u << (MAX_BITS - disp));
      else
        n >>= disp;
    }
  }
  pushunsigned(L, n);
  return 1;
}


/* bit32.rol(n, disp) - rotate left */
static int bit32_rol(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  disp = disp & 31;
  n = (n << disp) | (n >> (32 - disp));
  pushunsigned(L, n);
  return 1;
}


/* bit32.ror(n, disp) - rotate right */
static int bit32_ror(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  disp = disp & 31;
  n = (n >> disp) | (n << (32 - disp));
  pushunsigned(L, n);
  return 1;
}


/* bit32.bswap(n) - byte swap */
static int bit32_bswap(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  n = ((n & 0xFF00FF00) >> 8) | ((n & 0x00FF00FF) << 8);
  n = ((n & 0xFFFF0000) >> 16) | ((n & 0x0000FFFF) << 16);
  pushunsigned(L, n);
  return 1;
}


/* bit32.extract(n, field, width) - extract bits */
static int bit32_extract(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer field = luaL_checkinteger(L, 2);
  lua_Integer width = luaL_optinteger(L, 3, 1);
  if (field < 0 || field + width > MAX_BITS)
    luaL_error(L, "field/bit width out of range");
  n = (n >> field) & ((1u << width) - 1);
  pushunsigned(L, n);
  return 1;
}


/* bit32.replace(n, v, field, width) - replace bits */
static int bit32_replace(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Unsigned v = checkunsigned(L, 2);
  lua_Integer field = luaL_checkinteger(L, 3);
  lua_Integer width = luaL_optinteger(L, 4, 1);
  if (field < 0 || field + width > MAX_BITS)
    luaL_error(L, "field/bit width out of range");
  {
    lua_Unsigned mask = ((1u << width) - 1) << field;
    n = (n & ~mask) | ((v & ((1u << width) - 1)) << field);
  }
  pushunsigned(L, n);
  return 1;
}


/* bit32.neg(a, b) - unsigned subtraction */
static int bit32_neg(lua_State *L) {
  lua_Unsigned a = checkunsigned(L, 1);
  lua_Unsigned b = checkunsigned(L, 2);
  pushunsigned(L, a - b);
  return 1;
}


/* bit32.add(a, b) - unsigned addition with overflow */
static int bit32_add(lua_State *L) {
  lua_Unsigned a = checkunsigned(L, 1);
  lua_Unsigned b = checkunsigned(L, 2);
  pushunsigned(L, a + b);
  return 1;
}


/* bit32.sub(a, b) - unsigned subtraction with underflow */
static int bit32_sub(lua_State *L) {
  lua_Unsigned a = checkunsigned(L, 1);
  lua_Unsigned b = checkunsigned(L, 2);
  pushunsigned(L, a - b);
  return 1;
}


/* bit32.mul(a, b) - unsigned multiplication */
static int bit32_mul(lua_State *L) {
  lua_Unsigned a = checkunsigned(L, 1);
  lua_Unsigned b = checkunsigned(L, 2);
  pushunsigned(L, a * b);
  return 1;
}


/* bit32.test(a, b) - test if (a & b) != 0 */
static int bit32_test(lua_State *L) {
  lua_Unsigned a = checkunsigned(L, 1);
  lua_Unsigned b = checkunsigned(L, 2);
  lua_pushboolean(L, (a & b) != 0);
  return 1;
}


/* bit32.any(...) - test if any bit is set */
static int bit32_any(lua_State *L) {
  int n = lua_gettop(L);
  lua_Unsigned w = 0;
  for (int i = 1; i <= n; i++)
    w |= checkunsigned(L, i);
  lua_pushboolean(L, w != 0);
  return 1;
}


/* bit32.all(...) - test if all bits are set */
static int bit32_all(lua_State *L) {
  int n = lua_gettop(L);
  lua_Unsigned w = ~0u;
  for (int i = 1; i <= n; i++)
    w &= checkunsigned(L, i);
  lua_pushboolean(L, w != 0);
  return 1;
}


/* bit32.count(n) - count number of 1 bits */
static int bit32_count(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  int c = 0;
  while (n) {
    n &= (n - 1);
    c++;
  }
  lua_pushinteger(L, c);
  return 1;
}


/* bit32.leadingzeros(n) - count leading zeros */
static int bit32_leadingzeros(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  int c = 0;
  if (n == 0) {
    lua_pushinteger(L, MAX_BITS);
    return 1;
  }
  while (!(n & (1u << 31))) {
    n <<= 1;
    c++;
  }
  lua_pushinteger(L, c);
  return 1;
}


/* bit32.trailingzeros(n) - count trailing zeros */
static int bit32_trailingzeros(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  int c = 0;
  if (n == 0) {
    lua_pushinteger(L, MAX_BITS);
    return 1;
  }
  while (!(n & 1)) {
    n >>= 1;
    c++;
  }
  lua_pushinteger(L, c);
  return 1;
}


/* bit32.parity(n) - parity (odd/even number of 1 bits) */
static int bit32_parity(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  int p = 0;
  while (n) {
    n &= (n - 1);
    p ^= 1;
  }
  lua_pushboolean(L, p);
  return 1;
}


/* bit32.popcount(n) - alias for count */
static int bit32_popcount(lua_State *L) {
  return bit32_count(L);
}


/* bit32.rol8(n, disp) - rotate left byte */
static int bit32_rol8(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  disp = disp & 7;
  n = ((n << disp) | (n >> (8 - disp))) & 0xFF;
  pushunsigned(L, n);
  return 1;
}


/* bit32.ror8(n, disp) - rotate right byte */
static int bit32_ror8(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  disp = disp & 7;
  n = ((n >> disp) | (n << (8 - disp))) & 0xFF;
  pushunsigned(L, n);
  return 1;
}


/* bit32.rol16(n, disp) - rotate left word */
static int bit32_rol16(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  disp = disp & 15;
  n = ((n << disp) | (n >> (16 - disp))) & 0xFFFF;
  pushunsigned(L, n);
  return 1;
}


/* bit32.ror16(n, disp) - rotate right word */
static int bit32_ror16(lua_State *L) {
  lua_Unsigned n = checkunsigned(L, 1);
  lua_Integer disp = luaL_checkinteger(L, 2);
  disp = disp & 15;
  n = ((n >> disp) | (n << (16 - disp))) & 0xFFFF;
  pushunsigned(L, n);
  return 1;
}


static const luaL_Reg bit32_funcs[] = {
  {"band", bit32_band},
  {"bor", bit32_bor},
  {"bxor", bit32_bxor},
  {"bnot", bit32_bnot},
  {"lshift", bit32_lshift},
  {"rshift", bit32_rshift},
  {"arshift", bit32_arshift},
  {"rol", bit32_rol},
  {"ror", bit32_ror},
  {"bswap", bit32_bswap},
  {"extract", bit32_extract},
  {"replace", bit32_replace},
  {"neg", bit32_neg},
  {"add", bit32_add},
  {"sub", bit32_sub},
  {"mul", bit32_mul},
  {"test", bit32_test},
  {"any", bit32_any},
  {"all", bit32_all},
  {"count", bit32_count},
  {"leadingzeros", bit32_leadingzeros},
  {"trailingzeros", bit32_trailingzeros},
  {"parity", bit32_parity},
  {"popcount", bit32_popcount},
  {"rol8", bit32_rol8},
  {"ror8", bit32_ror8},
  {"rol16", bit32_rol16},
  {"ror16", bit32_ror16},
  {NULL, NULL}
};


LUAMOD_API int luaopen_bit32(lua_State *L) {
  luaL_newlib(L, bit32_funcs);
  return 1;
}
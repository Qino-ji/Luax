/*
** $Id: lbit32lib.c $
** Bitwise operations library with extended functionality
** See Copyright Notice in lua.h
*/

#include <limits.h>
#include <stdint.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


/* bit32 library namespace */
static const char BITLIBNAME[] = "bit32";


/* helper: get unsigned integer from lua argument */
static uint32_t luaL_checkuint32 (lua_State *L, int arg) {
  lua_Integer x = luaL_checkinteger(L, arg);
  return (uint32_t)x;
}


/* bit32.band (a [, b, ...]) -> x
** Returns the bitwise AND of all arguments. */
static int bit32_band (lua_State *L) {
  int n = lua_gettop(L);
  uint32_t result = (uint32_t)(~0u);
  for (int i = 1; i <= n; i++) {
    result &= luaL_checkuint32(L, i);
  }
  lua_pushinteger(L, (lua_Integer)result);
  return 1;
}


/* bit32.bor (a [, b, ...]) -> x
** Returns the bitwise OR of all arguments. */
static int bit32_bor (lua_State *L) {
  int n = lua_gettop(L);
  uint32_t result = 0;
  for (int i = 1; i <= n; i++) {
    result |= luaL_checkuint32(L, i);
  }
  lua_pushinteger(L, (lua_Integer)result);
  return 1;
}


/* bit32.bxor (a [, b, ...]) -> x
** Returns the bitwise XOR of all arguments. */
static int bit32_bxor (lua_State *L) {
  int n = lua_gettop(L);
  uint32_t result = 0;
  for (int i = 1; i <= n; i++) {
    result ^= luaL_checkuint32(L, i);
  }
  lua_pushinteger(L, (lua_Integer)result);
  return 1;
}


/* bit32.bnot (a) -> x
** Returns the bitwise NOT of a. */
static int bit32_bnot (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  lua_pushinteger(L, (lua_Integer)(~a));
  return 1;
}


/* bit32.lshift (a, s) -> x
** Returns a shifted left by s bits. */
static int bit32_lshift (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2);
  if (s < 0) {  /* negative shift is right shift */
    s = -s;
    if ((size_t)s >= sizeof(a) * CHAR_BIT) {
      lua_pushinteger(L, 0);
    } else {
      lua_pushinteger(L, (lua_Integer)(a >> s));
    }
  } else if ((size_t)s >= sizeof(a) * CHAR_BIT) {
    lua_pushinteger(L, 0);
  } else {
    lua_pushinteger(L, (lua_Integer)(a << s));
  }
  return 1;
}


/* bit32.rshift (a, s) -> x
** Returns a shifted right by s bits (arithmetic). */
static int bit32_rshift (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2);
  if (s < 0) {  /* negative shift is left shift */
    s = -s;
    if ((size_t)s >= sizeof(a) * CHAR_BIT) {
      lua_pushinteger(L, 0);
    } else {
      lua_pushinteger(L, (lua_Integer)(a << s));
    }
  } else if ((size_t)s >= sizeof(a) * CHAR_BIT) {
    lua_pushinteger(L, 0);
  } else {
    lua_pushinteger(L, (lua_Integer)(a >> s));
  }
  return 1;
}


/* bit32.arshift (a, s) -> x
** Returns a shifted right by s bits (arithmetic, preserves sign). */
static int bit32_arshift (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2);
  if (s < 0) {  /* negative shift is left shift */
    s = -s;
    if ((size_t)s >= sizeof(a) * CHAR_BIT) {
      lua_pushinteger(L, 0);
    } else {
      lua_pushinteger(L, (lua_Integer)(a << s));
    }
  } else if ((size_t)s >= sizeof(a) * CHAR_BIT) {
    if (a & (1u << 31))  /* sign bit is set */
      lua_pushinteger(L, (lua_Integer)(~0u));
    else
      lua_pushinteger(L, 0);
  } else if (a & (1u << 31)) {  /* arithmetic right shift */
    lua_pushinteger(L, (lua_Integer)((a >> s) | (~0u << (32 - s))));
  } else {
    lua_pushinteger(L, (lua_Integer)(a >> s));
  }
  return 1;
}


/* bit32.rol (a, s) -> x
** Returns a rotated left by s bits. */
static int bit32_rol (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2);
  s = s & 31;
  lua_pushinteger(L, (lua_Integer)((a << s) | (a >> (32 - s))));
  return 1;
}


/* bit32.ror (a, s) -> x
** Returns a rotated right by s bits. */
static int bit32_ror (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2);
  s = s & 31;
  lua_pushinteger(L, (lua_Integer)((a >> s) | (a << (32 - s))));
  return 1;
}


/* bit32.bswap (a) -> x
** Returns a with bytes swapped (endianness conversion). */
static int bit32_bswap (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  a = ((a & 0x000000FF) << 24) |
      ((a & 0x0000FF00) << 8) |
      ((a & 0x00FF0000) >> 8) |
      ((a & 0xFF000000) >> 24);
  lua_pushinteger(L, (lua_Integer)a);
  return 1;
}


/* bit32.extract (a, field [, width]) -> x
** Extracts bits from a at position field with given width. */
static int bit32_extract (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int field = (int)luaL_checkinteger(L, 2);
  int width = (int)luaL_optinteger(L, 3, 1);
  if (field < 0 || field > 31 || width < 1 || width > 32 || field + width > 32) {
    return luaL_error(L, "invalid bit field specification");
  }
  if (width == 32) {
    lua_pushinteger(L, (lua_Integer)a);
  } else {
    uint32_t mask = (width == 32) ? ~0u : ((1u << width) - 1);
    lua_pushinteger(L, (lua_Integer)((a >> field) & mask));
  }
  return 1;
}


/* bit32.replace (a, v, field [, width]) -> x
** Replaces bits in a at position field with v. */
static int bit32_replace (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  uint32_t v = luaL_checkuint32(L, 2);
  int field = (int)luaL_checkinteger(L, 3);
  int width = (int)luaL_optinteger(L, 4, 1);
  if (field < 0 || field > 31 || width < 1 || width > 32 || field + width > 32) {
    return luaL_error(L, "invalid bit field specification");
  }
  uint32_t mask = (width == 32) ? ~0u : ((1u << width) - 1);
  a = (a & ~(mask << field)) | ((v & mask) << field);
  lua_pushinteger(L, (lua_Integer)a);
  return 1;
}


/* bit32.neg (a) -> x
** Returns two's complement negation of a. */
static int bit32_neg (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  lua_pushinteger(L, (lua_Integer)(~a + 1));
  return 1;
}


/* bit32.add (a, b) -> x
** Returns a + b (mod 2^32). */
static int bit32_add (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  uint32_t b = luaL_checkuint32(L, 2);
  lua_pushinteger(L, (lua_Integer)(a + b));
  return 1;
}


/* bit32.sub (a, b) -> x
** Returns a - b (mod 2^32). */
static int bit32_sub (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  uint32_t b = luaL_checkuint32(L, 2);
  lua_pushinteger(L, (lua_Integer)(a - b));
  return 1;
}


/* bit32.mul (a, b) -> x
** Returns a * b (mod 2^32). */
static int bit32_mul (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  uint32_t b = luaL_checkuint32(L, 2);
  lua_pushinteger(L, (lua_Integer)(a * b));
  return 1;
}


/* bit32.test (a, b) -> bool
** Returns true if (a & b) != 0. */
static int bit32_test (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  uint32_t b = luaL_checkuint32(L, 2);
  lua_pushboolean(L, (a & b) != 0);
  return 1;
}


/* bit32.any (a [, b, ...]) -> bool
** Returns true if any argument is non-zero. */
static int bit32_any (lua_State *L) {
  int n = lua_gettop(L);
  for (int i = 1; i <= n; i++) {
    if (luaL_checkuint32(L, i) != 0) {
      lua_pushboolean(L, 1);
      return 1;
    }
  }
  lua_pushboolean(L, 0);
  return 1;
}


/* bit32.all (a [, b, ...]) -> bool
** Returns true if all arguments are non-zero. */
static int bit32_all (lua_State *L) {
  int n = lua_gettop(L);
  for (int i = 1; i <= n; i++) {
    if (luaL_checkuint32(L, i) == 0) {
      lua_pushboolean(L, 0);
      return 1;
    }
  }
  lua_pushboolean(L, 1);
  return 1;
}


/* bit32.count (a) -> n
** Returns the number of 1 bits in a. */
static int bit32_count (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  /* Brian Kernighan's algorithm */
  int count = 0;
  while (a) {
    a &= (a - 1);
    count++;
  }
  lua_pushinteger(L, count);
  return 1;
}


/* bit32.leadingzeros (a) -> n
** Returns the number of leading zeros in a. */
static int bit32_leadingzeros (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int count = 0;
  if (a & 0xFFFF0000u) { a >>= 16; count += 16; }
  if (a & 0xFF00u)     { a >>= 8;  count += 8; }
  if (a & 0xF0u)       { a >>= 4;  count += 4; }
  if (a & 0xCu)        { a >>= 2;  count += 2; }
  if (a & 0x2u)        { count += 1; }
  if (a & 0x1u)        { /* already counted */ }
  else { count++; }
  lua_pushinteger(L, 32 - count);
  return 1;
}


/* bit32.trailingzeros (a) -> n
** Returns the number of trailing zeros in a. */
static int bit32_trailingzeros (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  if (a == 0) {
    lua_pushinteger(L, 32);
    return 1;
  }
  int count = 0;
  if (!(a & 0xFFFFu)) { a >>= 16; count += 16; }
  if (!(a & 0xFFu))   { a >>= 8;  count += 8; }
  if (!(a & 0xFu))    { a >>= 4;  count += 4; }
  if (!(a & 0x3u))    { a >>= 2;  count += 2; }
  if (!(a & 0x1u))    { count += 1; }
  lua_pushinteger(L, count);
  return 1;
}


/* bit32.Parity (a) -> n
** Returns 1 if odd number of 1 bits, 0 if even. */
static int bit32_parity (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  a ^= a >> 16;
  a ^= a >> 8;
  a ^= a >> 4;
  a ^= a >> 2;
  a ^= a >> 1;
  lua_pushinteger(L, a & 1);
  return 1;
}


/* bit32.popcount (a) -> n
** Alias for bit32.count. */
static int bit32_popcount (lua_State *L) {
  return bit32_count(L);
}


/* bit32.rol8 (a, s) -> x
** Rotate left by s within 8-bit field. */
static int bit32_rol8 (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2) & 7;
  a = (a << s) | ((a >> (8 - s)) & ((1u << s) - 1));
  lua_pushinteger(L, (lua_Integer)(a & 0xFF));
  return 1;
}


/* bit32.ror8 (a, s) -> x
** Rotate right by s within 8-bit field. */
static int bit32_ror8 (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2) & 7;
  a = ((a >> s) | (a << (8 - s))) & 0xFF;
  lua_pushinteger(L, (lua_Integer)a);
  return 1;
}


/* bit32.rol16 (a, s) -> x
** Rotate left by s within 16-bit field. */
static int bit32_rol16 (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2) & 15;
  a = (a << s) | (a >> (16 - s));
  lua_pushinteger(L, (lua_Integer)(a & 0xFFFF));
  return 1;
}


/* bit32.ror16 (a, s) -> x
** Rotate right by s within 16-bit field. */
static int bit32_ror16 (lua_State *L) {
  uint32_t a = luaL_checkuint32(L, 1);
  int s = (int)luaL_checkinteger(L, 2) & 15;
  a = ((a >> s) | (a << (16 - s))) & 0xFFFF;
  lua_pushinteger(L, (lua_Integer)a);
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


LUAMOD_API int luaopen_bit32 (lua_State *L) {
  luaL_newlib(L, bit32_funcs);
  lua_pushinteger(L, 32);
  lua_setfield(L, -2, "n");  /* bit32.n = 32 */
  return 1;
}
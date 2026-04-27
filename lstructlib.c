/*
** $Id: lstructlib.c $
** Binary struct pack/unpack library
** See Copyright Notice in lua.h
*/

#include <string.h>
#include <limits.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


#define STRUCTLIBNAME    "struct"

#define MAXSIZE          256


/* format characters */
typedef enum {
  STRUCT_INT8,
  STRUCT_UINT8,
  STRUCT_INT16,
  STRUCT_UINT16,
  STRUCT_INT32,
  STRUCT_UINT32,
  STRUCT_INT64,
  STRUCT_UINT64,
  STRUCT_FLOAT,
  STRUCT_DOUBLE,
  STRUCT_CHAR,
  STRUCT_STRING,
  STRUCT_BOOL,
  STRUCT_PAD,
  STRUCT_END
} StructType;


/* get type from format character */
static StructType get_type (char fmt) {
  switch (fmt) {
    case 'b': return STRUCT_INT8;
    case 'B': return STRUCT_UINT8;
    case 'h': return STRUCT_INT16;
    case 'H': return STRUCT_UINT16;
    case 'i': case 'l': return STRUCT_INT32;
    case 'I': case 'L': return STRUCT_UINT32;
    case 'q': return STRUCT_INT64;
    case 'Q': return STRUCT_UINT64;
    case 'f': return STRUCT_FLOAT;
    case 'd': return STRUCT_DOUBLE;
    case 'c': return STRUCT_CHAR;
    case 's': return STRUCT_STRING;
    case 'b': return STRUCT_BOOL;
    case 'x': return STRUCT_PAD;
    default: return STRUCT_END;
  }
}


/* get size of type */
static size_t get_size (StructType t) {
  switch (t) {
    case STRUCT_INT8:
    case STRUCT_UINT8:
    case STRUCT_CHAR:
    case STRUCT_BOOL:
      return 1;
    case STRUCT_INT16:
    case STRUCT_UINT16:
      return 2;
    case STRUCT_INT32:
    case STRUCT_UINT32:
    case STRUCT_FLOAT:
      return 4;
    case STRUCT_INT64:
    case STRUCT_UINT64:
    case STRUCT_DOUBLE:
      return 8;
    default:
      return 0;
  }
}


/* pack integer (big endian) */
static void pack_int (char *buf, uint64_t val, size_t size, int issigned) {
  for (size_t i = 0; i < size; i++) {
    buf[size - 1 - i] = (char)(val & 0xFF);
    val >>= 8;
  }
  if (issigned && (buf[0] & 0x80)) {  /* negative */
    for (size_t i = size; i < MAXSIZE; i++) {
      buf[i] = 0xFF;
    }
  }
}


/* unpack integer (big endian) */
static uint64_t unpack_int (const char *buf, size_t size, int issigned) {
  uint64_t val = 0;
  for (size_t i = 0; i < size; i++) {
    val = (val << 8) | ((unsigned char)buf[i]);
  }
  if (issigned && (buf[0] & 0x80)) {  /* negative */
    for (size_t i = size; i < sizeof(val); i++) {
      val |= ((uint64_t)0xFF << (i * 8));
    }
  }
  return val;
}


/* pack float (big endian, IEEE 754) */
static void pack_float (char *buf, float val) {
  union { float f; uint32_t u; } conv;
  conv.f = val;
  pack_int(buf, conv.u, 4, 0);
}


/* unpack float */
static float unpack_float (const char *buf) {
  union { float f; uint32_t u; } conv;
  conv.u = (uint32_t)unpack_int(buf, 4, 0);
  return conv.f;
}


/* pack double (big endian, IEEE 754) */
static void pack_double (char *buf, double val) {
  union { double d; uint64_t u; } conv;
  conv.d = val;
  pack_int(buf, conv.u, 8, 0);
}


/* unpack double */
static double unpack_double (const char *buf) {
  union { double d; uint64_t u; } conv;
  conv.u = unpack_int(buf, 8, 0);
  return conv.d;
}


/* struct.pack (format, val1, val2, ...) -> binary
** Packs values into a binary string according to format. */
static int struct_pack (lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  size_t totalsize = 0;
  
  /* first pass: calculate total size */
  const char *p = fmt;
  int arg = 2;
  while (*p) {
    if (*p == ' ') { p++; continue; }  /* skip spaces */
    if (*p == 'x') {  /* padding */
      int count = 1;
      if (p[1] >= '0' && p[1] <= '9') {
        count = p[1] - '0';
        if (p[2] >= '0' && p[2] <= '9') {
          count = count * 10 + (p[2] - '0');
          p += 2;
        } else {
          p++;
        }
      }
      totalsize += count;
      p++;
      continue;
    }
    if (*p == 's') {  /* string with length prefix */
      totalsize += 2;  /* 2-byte length */
      p++;
      continue;
    }
    if (*p == '[') {  /* count */
      p++;
      int count = 0;
      while (*p >= '0' && *p <= '9') {
        count = count * 10 + (*p - '0');
        p++;
      }
      if (*p == ']') p++;
      if (*p) {
        StructType t = get_type(*p);
        totalsize += count * get_size(t);
      }
      continue;
    }
    StructType t = get_type(*p);
    if (t == STRUCT_END) {
      return luaL_error(L, "invalid format '%c'", *p);
    }
    totalsize += get_size(t);
    p++;
  }
  
  /* allocate result */
  char *buf = luaL_buffinit(L);
  luaL_addsize(&buf, totalsize);
  char *result = luaL_buffaddr(L);
  memset(result, 0, totalsize);
  
  /* second pass: pack values */
  p = fmt;
  char *pos = result;
  arg = 2;
  
  while (*p) {
    if (*p == ' ') { p++; continue; }
    if (*p == 'x') {
      int count = 1;
      if (p[1] >= '0' && p[1] <= '9') {
        count = p[1] - '0';
        if (p[2] >= '0' && p[2] <= '9') {
          count = count * 10 + (p[2] - '0');
          p += 2;
        } else {
          p++;
        }
      }
      pos += count;
      p++;
      continue;
    }
    if (*p == 's') {
      size_t len;
      const char *s = luaL_checklstring(L, arg++, &len);
      if (len > 0xFFFF) len = 0xFFFF;
      pack_int(pos, len, 2, 0);
      pos += 2;
      memcpy(pos, s, len);
      pos += len;
      p++;
      continue;
    }
    if (*p == '[') {
      p++;
      int count = 0;
      while (*p >= '0' && *p <= '9') {
        count = count * 10 + (*p - '0');
        p++;
      }
      if (*p == ']') p++;
      if (*p == 'c') {  /* char array */
        const char *s = luaL_checkstring(L, arg++);
        size_t len = strlen(s);
        if (len > (size_t)count) len = count;
        memcpy(pos, s, len);
        if (len < (size_t)count) memset(pos + len, 0, count - len);
        pos += count;
        p++;
        continue;
      }
      StructType t = get_type(*p);
      for (int i = 0; i < count; i++) {
        switch (t) {
          case STRUCT_INT8:
          case STRUCT_UINT8:
            pack_int(pos, (uint8_t)luaL_checkinteger(L, arg), 1, t == STRUCT_INT8);
            break;
          case STRUCT_INT16:
          case STRUCT_UINT16:
            pack_int(pos, (uint16_t)luaL_checkinteger(L, arg), 2, t == STRUCT_INT16);
            break;
          case STRUCT_INT32:
          case STRUCT_UINT32:
            pack_int(pos, (uint32_t)luaL_checkinteger(L, arg), 4, t == STRUCT_INT32);
            break;
          case STRUCT_INT64:
          case STRUCT_UINT64:
            pack_int(pos, (uint64_t)luaL_checkinteger(L, arg), 8, t == STRUCT_INT64);
            break;
          case STRUCT_FLOAT:
            pack_float(pos, (float)luaL_checknumber(L, arg));
            break;
          case STRUCT_DOUBLE:
            pack_double(pos, luaL_checknumber(L, arg));
            break;
          default:
            break;
        }
        pos += get_size(t);
        arg++;
      }
      p++;
      continue;
    }
    
    StructType t = get_type(*p);
    switch (t) {
      case STRUCT_INT8:
      case STRUCT_UINT8:
        pack_int(pos, (uint8_t)luaL_checkinteger(L, arg), 1, t == STRUCT_INT8);
        break;
      case STRUCT_INT16:
      case STRUCT_UINT16:
        pack_int(pos, (uint16_t)luaL_checkinteger(L, arg), 2, t == STRUCT_INT16);
        break;
      case STRUCT_INT32:
      case STRUCT_UINT32:
        pack_int(pos, (uint32_t)luaL_checkinteger(L, arg), 4, t == STRUCT_INT32);
        break;
      case STRUCT_INT64:
      case STRUCT_UINT64:
        pack_int(pos, (uint64_t)luaL_checkinteger(L, arg), 8, t == STRUCT_INT64);
        break;
      case STRUCT_FLOAT:
        pack_float(pos, (float)luaL_checknumber(L, arg));
        break;
      case STRUCT_DOUBLE:
        pack_double(pos, luaL_checknumber(L, arg));
        break;
      case STRUCT_CHAR: {
        const char *s = luaL_checkstring(L, arg);
        *pos = s[0];
        break;
      }
      case STRUCT_BOOL:
        *pos = lua_toboolean(L, arg) ? 1 : 0;
        break;
      default:
        break;
    }
    pos += get_size(t);
    arg++;
    p++;
  }
  
  luaL_pushresult(L);
  return 1;
}


/* struct.unpack (format, data [, pos]) -> val1, val2, ...
** Unpacks values from a binary string according to format. */
static int struct_unpack (lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  size_t len;
  const char *data = luaL_checklstring(L, 2, &len);
  size_t pos = (size_t)luaL_optinteger(L, 3, 1) - 1;
  
  if (pos >= len) {
    return luaL_error(L, "position out of range");
  }
  
  int nresults = 0;
  const char *p = fmt;
  
  while (*p) {
    if (*p == ' ') { p++; continue; }
    if (pos >= len) break;
    
    if (*p == 'x') {
      int count = 1;
      if (p[1] >= '0' && p[1] <= '9') {
        count = p[1] - '0';
        if (p[2] >= '0' && p[2] <= '9') {
          count = count * 10 + (p[2] - '0');
          p += 2;
        } else {
          p++;
        }
      }
      pos += count;
      p++;
      continue;
    }
    if (*p == 's') {
      if (pos + 2 > len) break;
      uint16_t slen = (uint16_t)unpack_int(data + pos, 2, 0);
      pos += 2;
      if (pos + slen > len) slen = (uint16_t)(len - pos);
      lua_pushlstring(L, data + pos, slen);
      pos += slen;
      nresults++;
      p++;
      continue;
    }
    if (*p == '[') {
      p++;
      int count = 0;
      while (*p >= '0' && *p <= '9') {
        count = count * 10 + (*p - '0');
        p++;
      }
      if (*p == ']') p++;
      if (*p == 'c') {
        if (pos + count > len) count = (int)(len - pos);
        lua_pushlstring(L, data + pos, count);
        pos += count;
        nresults++;
        p++;
        continue;
      }
      StructType t = get_type(*p);
      for (int i = 0; i < count; i++) {
        if (pos + get_size(t) > len) break;
        switch (t) {
          case STRUCT_INT8:
          case STRUCT_UINT8:
            lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 1, t == STRUCT_INT8));
            break;
          case STRUCT_INT16:
          case STRUCT_UINT16:
            lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 2, t == STRUCT_INT16));
            break;
          case STRUCT_INT32:
          case STRUCT_UINT32:
            lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 4, t == STRUCT_INT32));
            break;
          case STRUCT_INT64:
          case STRUCT_UINT64:
            lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 8, t == STRUCT_INT64));
            break;
          case STRUCT_FLOAT:
            lua_pushnumber(L, (lua_Number)unpack_float(data + pos));
            break;
          case STRUCT_DOUBLE:
            lua_pushnumber(L, unpack_double(data + pos));
            break;
          default:
            break;
        }
        pos += get_size(t);
        nresults++;
      }
      p++;
      continue;
    }
    
    StructType t = get_type(*p);
    if (pos + get_size(t) > len) break;
    
    switch (t) {
      case STRUCT_INT8:
      case STRUCT_UINT8:
        lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 1, t == STRUCT_INT8));
        break;
      case STRUCT_INT16:
      case STRUCT_UINT16:
        lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 2, t == STRUCT_INT16));
        break;
      case STRUCT_INT32:
      case STRUCT_UINT32:
        lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 4, t == STRUCT_INT32));
        break;
      case STRUCT_INT64:
      case STRUCT_UINT64:
        lua_pushinteger(L, (lua_Integer)unpack_int(data + pos, 8, t == STRUCT_INT64));
        break;
      case STRUCT_FLOAT:
        lua_pushnumber(L, (lua_Number)unpack_float(data + pos));
        break;
      case STRUCT_DOUBLE:
        lua_pushnumber(L, unpack_double(data + pos));
        break;
      case STRUCT_CHAR:
        lua_pushlstring(L, data + pos, 1);
        break;
      case STRUCT_BOOL:
        lua_pushboolean(L, data[pos] != 0);
        break;
      default:
        break;
    }
    pos += get_size(t);
    nresults++;
    p++;
  }
  
  /* return position as last value */
  lua_pushinteger(L, (lua_Integer)(pos + 1));
  return nresults + 1;
}


/* struct.size (format) -> size
** Returns the size of a format string. */
static int struct_size (lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  size_t totalsize = 0;
  const char *p = fmt;
  
  while (*p) {
    if (*p == ' ') { p++; continue; }
    if (*p == 'x') {
      int count = 1;
      if (p[1] >= '0' && p[1] <= '9') {
        count = p[1] - '0';
        if (p[2] >= '0' && p[2] <= '9') {
          count = count * 10 + (p[2] - '0');
          p += 2;
        } else {
          p++;
        }
      }
      totalsize += count;
      p++;
      continue;
    }
    if (*p == 's') {
      totalsize += 2;  /* length prefix + string */
      p++;
      continue;
    }
    if (*p == '[') {
      p++;
      int count = 0;
      while (*p >= '0' && *p <= '9') {
        count = count * 10 + (*p - '0');
        p++;
      }
      if (*p == ']') p++;
      if (*p) {
        StructType t = get_type(*p);
        totalsize += count * get_size(t);
      }
      p++;
      continue;
    }
    StructType t = get_type(*p);
    if (t == STRUCT_END) {
      return luaL_error(L, "invalid format '%c'", *p);
    }
    totalsize += get_size(t);
    p++;
  }
  
  lua_pushinteger(L, (lua_Integer)totalsize);
  return 1;
}


/* struct.iter (format, data) -> iterator
** Returns an iterator for unpacking. */
static int struct_iter (lua_State *L) {
  /* TODO: implement iterator */
  return luaL_error(L, "struct.iter not yet implemented");
}


static const luaL_Reg struct_funcs[] = {
  {"pack", struct_pack},
  {"unpack", struct_unpack},
  {"size", struct_size},
  {"iter", struct_iter},
  {NULL, NULL}
};


LUAMOD_API int luaopen_struct (lua_State *L) {
  luaL_newlib(L, struct_funcs);
  /* version info */
  lua_pushstring(L, "1.0");
  lua_setfield(L, -2, "_VERSION");
  return 1;
}
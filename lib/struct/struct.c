/*
** lstructlib.c
** Binary Struct Pack/Unpack Library
** Format strings for packing/unpacking binary data
*/

#include <string.h>
#include <stdint.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


/* Maximum buffer size for packing */
#define MAX_BUFFER_SIZE	(1024 * 1024)  /* 1MB */

/* Struct format codes:
** b - int8_t
** B - uint8_t
** h - int16_t (little endian)
** H - uint16_t (little endian)
** i - int32_t (little endian)
** I - uint32_t (little endian)
** l - int32_t (little endian)
** L - uint32_t (little endian)
** q - int64_t (little endian)
** Q - uint64_t (little endian)
** f - float (32-bit)
** d - double (64-bit)
** c - char (1 byte, or [n] for n bytes)
** s - string (null-terminated, or [n] for fixed length)
** x - padding (1 byte)
** z - zero (1 byte of 0)
** * - remaining bytes as string
*/


/* Helper: get a 16-bit little endian value */
static uint16_t get16(const unsigned char *p) {
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/* Helper: get a 32-bit little endian value */
static uint32_t get32(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Helper: get a 64-bit little endian value */
static uint64_t get64(const unsigned char *p) {
  uint64_t lo = get32(p);
  uint64_t hi = get32(p + 4);
  return lo | (hi << 32);
}

/* Helper: put a 16-bit little endian value */
static void put16(unsigned char *p, uint16_t v) {
  p[0] = (unsigned char)(v & 0xFF);
  p[1] = (unsigned char)((v >> 8) & 0xFF);
}

/* Helper: put a 32-bit little endian value */
static void put32(unsigned char *p, uint32_t v) {
  p[0] = (unsigned char)(v & 0xFF);
  p[1] = (unsigned char)((v >> 8) & 0xFF);
  p[2] = (unsigned char)((v >> 16) & 0xFF);
  p[3] = (unsigned char)((v >> 24) & 0xFF);
}

/* Helper: put a 64-bit little endian value */
static void put64(unsigned char *p, uint64_t v) {
  put32(p, (uint32_t)(v & 0xFFFFFFFF));
  put32(p + 4, (uint32_t)((v >> 32) & 0xFFFFFFFF));
}


/* Parse format string and return size, also store format info */
typedef struct {
  char type;
  int count;  /* for [n] prefix */
  int size;   /* size in bytes */
} FormatItem;

static int parse_format(const char *fmt, FormatItem *items, int maxitems) {
  int n = 0;
  int i = 0;
  
  while (fmt[i] && n < maxitems) {
    if (fmt[i] >= '0' && fmt[i] <= '9') {
      /* Count prefix */
      int count = 0;
      while (fmt[i] >= '0' && fmt[i] <= '9') {
        count = count * 10 + (fmt[i] - '0');
        i++;
      }
      if (n > 0 && items[n-1].count == 0) {
        items[n-1].count = count;
        switch (items[n-1].type) {
          case 'c': items[n-1].size = count; break;
          case 's': items[n-1].size = count; break;
          default: break;
        }
      }
      continue;
    }
    
    items[n].type = fmt[i];
    items[n].count = 0;
    
    switch (fmt[i]) {
      case 'b': items[n].size = 1; break;   /* int8 */
      case 'B': items[n].size = 1; break;   /* uint8 */
      case 'h': items[n].size = 2; break;   /* int16 */
      case 'H': items[n].size = 2; break;   /* uint16 */
      case 'i': items[n].size = 4; break;   /* int32 */
      case 'I': items[n].size = 4; break;   /* uint32 */
      case 'l': items[n].size = 4; break;   /* int32 */
      case 'L': items[n].size = 4; break;   /* uint32 */
      case 'q': items[n].size = 8; break;   /* int64 */
      case 'Q': items[n].size = 8; break;   /* uint64 */
      case 'f': items[n].size = 4; break;   /* float */
      case 'd': items[n].size = 8; break;   /* double */
      case 'c': items[n].size = 1; break;   /* char */
      case 's': items[n].size = 1; break;   /* string */
      case 'x': items[n].size = 1; break;   /* padding */
      case 'z': items[n].size = 1; break;   /* zero */
      case '*': items[n].size = 0; break;   /* rest as string */
      default:
        return -1;  /* unknown format */
    }
    n++;
    i++;
  }
  
  return n;
}


/* Calculate total size needed for format */
static int calc_size(FormatItem *items, int nitems, int rest_len) {
  int size = 0;
  for (int i = 0; i < nitems; i++) {
    if (items[i].type == '*') {
      size += rest_len;
    } else if (items[i].count > 0) {
      size += items[i].size * items[i].count;
    } else {
      size += items[i].size;
    }
  }
  return size;
}


/* struct.pack(format, ...) - pack values into binary string */
static int struct_pack(lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  int arg = 2;
  
  FormatItem items[64];
  int nitems = parse_format(fmt, items, 64);
  if (nitems < 0)
    luaL_error(L, "invalid format string");
  
  /* Calculate size first */
  int total_size = 0;
  for (int i = 0; i < nitems; i++) {
    if (items[i].type == '*') {
      /* For *, use remaining string length */
      size_t len;
      const char *s = luaL_checklstring(L, arg, &len);
      total_size += (int)len;
      arg++;
    } else if (items[i].count > 0) {
      total_size += items[i].size * items[i].count;
    } else {
      total_size += items[i].size;
    }
  }
  
  if (total_size > MAX_BUFFER_SIZE)
    luaL_error(L, "buffer too large");
  
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  unsigned char *buf = (unsigned char *)luaL_prepbuffsize(&b, total_size);
  int pos = 0;
  
  arg = 2;
  for (int i = 0; i < nitems; i++) {
    int cnt = (items[i].count > 0) ? items[i].count : 1;
    
    switch (items[i].type) {
      case 'b': {
        for (int j = 0; j < cnt; j++) {
          lua_Integer v = luaL_checkinteger(L, arg++);
          buf[pos++] = (unsigned char)(v & 0xFF);
        }
        break;
      }
      case 'B': {
        for (int j = 0; j < cnt; j++) {
          lua_Unsigned v = (lua_Unsigned)luaL_checkinteger(L, arg++);
          buf[pos++] = (unsigned char)(v & 0xFF);
        }
        break;
      }
      case 'h': {
        for (int j = 0; j < cnt; j++) {
          lua_Integer v = luaL_checkinteger(L, arg++);
          put16(buf + pos, (uint16_t)(v & 0xFFFF));
          pos += 2;
        }
        break;
      }
      case 'H': {
        for (int j = 0; j < cnt; j++) {
          lua_Unsigned v = (lua_Unsigned)luaL_checkinteger(L, arg++);
          put16(buf + pos, (uint16_t)(v & 0xFFFF));
          pos += 2;
        }
        break;
      }
      case 'i':
      case 'l': {
        for (int j = 0; j < cnt; j++) {
          lua_Integer v = luaL_checkinteger(L, arg++);
          put32(buf + pos, (uint32_t)(v & 0xFFFFFFFF));
          pos += 4;
        }
        break;
      }
      case 'I':
      case 'L': {
        for (int j = 0; j < cnt; j++) {
          lua_Unsigned v = (lua_Unsigned)luaL_checkinteger(L, arg++);
          put32(buf + pos, (uint32_t)(v & 0xFFFFFFFF));
          pos += 4;
        }
        break;
      }
      case 'q': {
        for (int j = 0; j < cnt; j++) {
          lua_Integer v = luaL_checkinteger(L, arg++);
          put64(buf + pos, (uint64_t)v);
          pos += 8;
        }
        break;
      }
      case 'Q': {
        for (int j = 0; j < cnt; j++) {
          lua_Unsigned v = (lua_Unsigned)luaL_checkinteger(L, arg++);
          put64(buf + pos, (uint64_t)v);
          pos += 8;
        }
        break;
      }
      case 'f': {
        for (int j = 0; j < cnt; j++) {
          float v = (float)luaL_checknumber(L, arg++);
          put32(buf + pos, *(uint32_t *)&v);
          pos += 4;
        }
        break;
      }
      case 'd': {
        for (int j = 0; j < cnt; j++) {
          double v = luaL_checknumber(L, arg++);
          put64(buf + pos, *(uint64_t *)&v);
          pos += 8;
        }
        break;
      }
      case 'c': {
        if (items[i].count > 0) {
          /* Fixed length string */
          size_t len;
          const char *s = luaL_checklstring(L, arg++, &len);
          int copy_len = (len < (size_t)items[i].size) ? (int)len : items[i].size;
          memcpy(buf + pos, s, copy_len);
          if (copy_len < items[i].size)
            memset(buf + pos + copy_len, 0, items[i].size - copy_len);
          pos += items[i].size;
        } else {
          /* Single char */
          int c = luaL_checkinteger(L, arg++);
          buf[pos++] = (unsigned char)(c & 0xFF);
        }
        break;
      }
      case 's': {
        if (items[i].count > 0) {
          /* Fixed length string */
          size_t len;
          const char *s = luaL_checklstring(L, arg++, &len);
          int copy_len = (len < (size_t)items[i].size) ? (int)len : items[i].size;
          memcpy(buf + pos, s, copy_len);
          if (copy_len < items[i].size)
            memset(buf + pos + copy_len, 0, items[i].size - copy_len);
          pos += items[i].size;
        } else {
          /* Null-terminated string */
          size_t len;
          const char *s = luaL_checklstring(L, arg++, &len);
          memcpy(buf + pos, s, len);
          pos += len + 1;
        }
        break;
      }
      case 'x': {
        for (int j = 0; j < cnt; j++)
          buf[pos++] = 0;
        break;
      }
      case 'z': {
        buf[pos++] = 0;
        break;
      }
      case '*': {
        size_t len;
        const char *s = luaL_checklstring(L, arg++, &len);
        memcpy(buf + pos, s, len);
        pos += len;
        break;
      }
      default:
        luaL_error(L, "invalid format '%c'", items[i].type);
    }
  }
  
  luaL_addsize(&b, pos);
  luaL_pushresult(&b);
  return 1;
}


/* struct.unpack(format, data [, pos]) - unpack values from binary string */
static int struct_unpack(lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  size_t data_len;
  const unsigned char *data = (const unsigned char *)luaL_checklstring(L, 2, &data_len);
  int pos = (int)luaL_optinteger(L, 3, 1) - 1;  /* 1-based to 0-based */
  
  if (pos < 0) pos = 0;
  
  FormatItem items[64];
  int nitems = parse_format(fmt, items, 64);
  if (nitems < 0)
    luaL_error(L, "invalid format string");
  
  int nresults = 0;
  
  for (int i = 0; i < nitems; i++) {
    int cnt = (items[i].count > 0) ? items[i].count : 1;
    
    /* Check bounds */
    if (pos + items[i].size * cnt > (int)data_len) {
      if (items[i].type != '*')
        luaL_error(L, "data too short for format");
    }
    
    switch (items[i].type) {
      case 'b': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)(int8_t)data[pos++]);
          nresults++;
        }
        break;
      }
      case 'B': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)data[pos++]);
          nresults++;
        }
        break;
      }
      case 'h': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)(int16_t)get16(data + pos));
          pos += 2;
          nresults++;
        }
        break;
      }
      case 'H': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)get16(data + pos));
          pos += 2;
          nresults++;
        }
        break;
      }
      case 'i':
      case 'l': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)(int32_t)get32(data + pos));
          pos += 4;
          nresults++;
        }
        break;
      }
      case 'I':
      case 'L': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)get32(data + pos));
          pos += 4;
          nresults++;
        }
        break;
      }
      case 'q': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)get64(data + pos));
          pos += 8;
          nresults++;
        }
        break;
      }
      case 'Q': {
        for (int j = 0; j < cnt; j++) {
          lua_pushinteger(L, (lua_Integer)get64(data + pos));
          pos += 8;
          nresults++;
        }
        break;
      }
      case 'f': {
        for (int j = 0; j < cnt; j++) {
          uint32_t bits = get32(data + pos);
          float v = *(float *)&bits;
          lua_pushnumber(L, v);
          pos += 4;
          nresults++;
        }
        break;
      }
      case 'd': {
        for (int j = 0; j < cnt; j++) {
          uint64_t bits = get64(data + pos);
          double v = *(double *)&bits;
          lua_pushnumber(L, v);
          pos += 8;
          nresults++;
        }
        break;
      }
      case 'c': {
        if (items[i].count > 0) {
          lua_pushlstring(L, (const char *)(data + pos), items[i].size);
          pos += items[i].size;
        } else {
          lua_pushlstring(L, (const char *)(data + pos), 1);
          pos++;
        }
        nresults++;
        break;
      }
      case 's': {
        if (items[i].count > 0) {
          /* Fixed length string */
          lua_pushlstring(L, (const char *)(data + pos), items[i].size);
          pos += items[i].size;
        } else {
          /* Null-terminated string */
          int len = 0;
          while (pos + len < (int)data_len && data[pos + len] != 0)
            len++;
          lua_pushlstring(L, (const char *)(data + pos), len);
          pos += len + 1;
        }
        nresults++;
        break;
      }
      case 'x': {
        pos += cnt;
        break;
      }
      case 'z': {
        pos++;
        break;
      }
      case '*': {
        int remaining = (int)data_len - pos;
        if (remaining > 0) {
          lua_pushlstring(L, (const char *)(data + pos), remaining);
          nresults++;
        }
        break;
      }
      default:
        luaL_error(L, "invalid format '%c'", items[i].type);
    }
  }
  
  /* Return position after unpack as last result */
  lua_pushinteger(L, pos + 1);
  nresults++;
  
  return nresults;
}


/* struct.size(format) - return size of format in bytes */
static int struct_size(lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  
  FormatItem items[64];
  int nitems = parse_format(fmt, items, 64);
  if (nitems < 0)
    luaL_error(L, "invalid format string");
  
  /* For size calculation, assume * means 0 (unknown) */
  int size = calc_size(items, nitems, 0);
  lua_pushinteger(L, size);
  return 1;
}


/* Iterator for struct.iter(format, data) */
typedef struct {
  const unsigned char *data;
  int pos;
  int len;
  FormatItem *items;
  int nitems;
  int curitem;
  int curcount;
} IterState;

static int iter_next(lua_State *L) {
  IterState *s = (IterState *)lua_touserdata(L, 1);
  
  if (s->curitem >= s->nitems)
    return 0;
  
  FormatItem *item = &s->items[s->curitem];
  
  if (s->curcount >= (item->count > 0 ? item->count : 1)) {
    s->curitem++;
    s->curcount = 0;
    if (s->curitem >= s->nitems)
      return 0;
    item = &s->items[s->curitem];
  }
  
  /* Push index */
  lua_pushinteger(L, s->curcount + 1);
  
  /* Push value based on type */
  switch (item->type) {
    case 'b':
      lua_pushinteger(L, (lua_Integer)(int8_t)s->data[s->pos]);
      s->pos++;
      break;
    case 'B':
      lua_pushinteger(L, (lua_Integer)s->data[s->pos]);
      s->pos++;
      break;
    case 'h':
      lua_pushinteger(L, (lua_Integer)(int16_t)get16(s->data + s->pos));
      s->pos += 2;
      break;
    case 'H':
      lua_pushinteger(L, (lua_Integer)get16(s->data + s->pos));
      s->pos += 2;
      break;
    case 'i':
    case 'l':
      lua_pushinteger(L, (lua_Integer)(int32_t)get32(s->data + s->pos));
      s->pos += 4;
      break;
    case 'I':
    case 'L':
      lua_pushinteger(L, (lua_Integer)get32(s->data + s->pos));
      s->pos += 4;
      break;
    case 'q':
      lua_pushinteger(L, (lua_Integer)get64(s->data + s->pos));
      s->pos += 8;
      break;
    case 'Q':
      lua_pushinteger(L, (lua_Integer)get64(s->data + s->pos));
      s->pos += 8;
      break;
    case 'f': {
      uint32_t bits = get32(s->data + s->pos);
      float v = *(float *)&bits;
      lua_pushnumber(L, v);
      s->pos += 4;
      break;
    }
    case 'd': {
      uint64_t bits = get64(s->data + s->pos);
      double v = *(double *)&bits;
      lua_pushnumber(L, v);
      s->pos += 8;
      break;
    }
    case 'c':
      if (item->count > 0) {
        lua_pushlstring(L, (const char *)(s->data + s->pos), item->size);
        s->pos += item->size;
      } else {
        lua_pushlstring(L, (const char *)(s->data + s->pos), 1);
        s->pos++;
      }
      break;
    case 's':
      if (item->count > 0) {
        lua_pushlstring(L, (const char *)(s->data + s->pos), item->size);
        s->pos += item->size;
      } else {
        int len = 0;
        while (s->pos + len < s->len && s->data[s->pos + len] != 0)
          len++;
        lua_pushlstring(L, (const char *)(s->data + s->pos), len);
        s->pos += len + 1;
      }
      break;
    case 'x':
      s->pos += (item->count > 0 ? item->count : 1);
      lua_pushnil(L);
      break;
    case 'z':
      s->pos++;
      lua_pushinteger(L, 0);
      break;
    default:
      luaL_error(L, "invalid format '%c'", item->type);
  }
  
  s->curcount++;
  return 2;  /* returns index and value */
}

static int struct_iter(lua_State *L) {
  const char *fmt = luaL_checkstring(L, 1);
  size_t data_len;
  const unsigned char *data = (const unsigned char *)luaL_checklstring(L, 2, &data_len);
  
  FormatItem *items = (FormatItem *)lua_newuserdata(L, sizeof(FormatItem) * 64);
  int nitems = parse_format(fmt, items, 64);
  if (nitems < 0)
    luaL_error(L, "invalid format string");
  
  IterState *s = (IterState *)lua_newuserdata(L, sizeof(IterState));
  s->data = data;
  s->pos = 0;
  s->len = (int)data_len;
  s->items = items;
  s->nitems = nitems;
  s->curitem = 0;
  s->curcount = 0;
  
  lua_pushcfunction(L, iter_next, "iter_next");
  lua_pushvalue(L, -3);  /* state userdata */
  return 2;
}


static const luaL_Reg struct_funcs[] = {
  {"pack", struct_pack},
  {"unpack", struct_unpack},
  {"size", struct_size},
  {"iter", struct_iter},
  {NULL, NULL}
};


LUAMOD_API int luaopen_struct(lua_State *L) {
  luaL_newlib(L, struct_funcs);
  return 1;
}
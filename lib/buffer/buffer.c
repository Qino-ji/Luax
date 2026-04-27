/*
** lbufferlib.c
** String Buffer/Builder Library
** Efficient string concatenation for large strings
*/

#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


/* Default buffer capacity */
#define DEFAULT_CAPACITY	256
#define MAX_CAPACITY		(1024 * 1024 * 16)  /* 16MB max */

/* Buffer structure */
typedef struct Buffer {
  char *data;
  int length;
  int capacity;
} Buffer;


/* Ensure buffer has enough capacity */
static void buffer_ensure(Buffer *b, int needed) {
  if (needed <= b->capacity)
    return;
  
  /* Grow capacity */
  int new_cap = b->capacity * 2;
  if (new_cap < needed)
    new_cap = needed;
  if (new_cap > MAX_CAPACITY)
    new_cap = MAX_CAPACITY;
  
  char *new_data = (char *)realloc(b->data, new_cap);
  if (!new_data)
    return;  /* Keep old data, will fail on write */
  
  b->data = new_data;
  b->capacity = new_cap;
}


/* Create new buffer */
static Buffer *buffer_new(lua_State *L, int capacity) {
  Buffer *b = (Buffer *)lua_newuserdata(L, sizeof(Buffer));
  if (capacity <= 0)
    capacity = DEFAULT_CAPACITY;
  
  b->data = (char *)malloc(capacity);
  if (!b->data) {
    b->data = (char *)malloc(DEFAULT_CAPACITY);
    capacity = DEFAULT_CAPACITY;
  }
  b->data[0] = '\0';
  b->length = 0;
  b->capacity = capacity;
  
  return b;
}


/* buffer.new([capacity]) - create new buffer */
static int buffer_newfunc(lua_State *L) {
  int capacity = (int)luaL_optinteger(L, 1, DEFAULT_CAPACITY);
  buffer_new(L, capacity);
  luaL_getmetatable(L, LUA_BUFFERLIBNAME);
  lua_setmetatable(L, -2);
  return 1;
}


/* buffer.from(str) - create buffer from string */
static int buffer_from(lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  
  Buffer *b = buffer_new(L, (int)len + 1);
  memcpy(b->data, s, len);
  b->data[len] = '\0';
  b->length = (int)len;
  
  luaL_getmetatable(L, LUA_BUFFERLIBNAME);
  lua_setmetatable(L, -2);
  return 1;
}


/* buffer.write(self, str) - append string */
static int buffer_write(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  size_t len;
  const char *s = luaL_checklstring(L, 2, &len);
  
  buffer_ensure(b, b->length + (int)len + 1);
  memcpy(b->data + b->length, s, len);
  b->length += (int)len;
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.writef(self, format, ...) - formatted write */
static int buffer_writef(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  const char *fmt = luaL_checkstring(L, 2);
  
  /* Calculate needed size */
  va_list ap1, ap2;
  va_start(ap1, fmt);
  va_copy(ap2, ap1);
  int len = vsnprintf(NULL, 0, fmt, ap2);
  va_end(ap2);
  va_end(ap1);
  
  if (len < 0)
    return luaL_error(L, "invalid format string");
  
  buffer_ensure(b, b->length + len + 1);
  
  va_start(ap1, fmt);
  vsnprintf(b->data + b->length, len + 1, fmt, ap1);
  va_end(ap1);
  
  b->length += len;
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.writeln(self, [str]) - write string with newline */
static int buffer_writeln(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  
  if (lua_gettop(L) >= 2 && !lua_isnil(L, 2)) {
    size_t len;
    const char *s = luaL_checklstring(L, 2, &len);
    buffer_ensure(b, b->length + len + 2);
    memcpy(b->data + b->length, s, len);
    b->length += (int)len;
  }
  
  buffer_ensure(b, b->length + 2);
  b->data[b->length++] = '\n';
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.writechar(self, char) - write single character */
static int buffer_writechar(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  int c = (int)luaL_checkinteger(L, 2);
  
  buffer_ensure(b, b->length + 2);
  b->data[b->length++] = (char)(c & 0xFF);
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.writei8(self, n) - write int8 */
static int buffer_writei8(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  int n = (int)luaL_checkinteger(L, 2);
  
  buffer_ensure(b, b->length + 2);
  b->data[b->length++] = (char)(n & 0xFF);
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.writei16(self, n) - write int16 little endian */
static int buffer_writei16(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  int n = (int)luaL_checkinteger(L, 2);
  
  buffer_ensure(b, b->length + 3);
  b->data[b->length++] = (char)(n & 0xFF);
  b->data[b->length++] = (char)((n >> 8) & 0xFF);
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.writei32(self, n) - write int32 little endian */
static int buffer_writei32(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  lua_Integer n = luaL_checkinteger(L, 2);
  
  buffer_ensure(b, b->length + 5);
  b->data[b->length++] = (char)(n & 0xFF);
  b->data[b->length++] = (char)((n >> 8) & 0xFF);
  b->data[b->length++] = (char)((n >> 16) & 0xFF);
  b->data[b->length++] = (char)((n >> 24) & 0xFF);
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.clear(self) - clear buffer */
static int buffer_clear(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  b->length = 0;
  if (b->data)
    b->data[0] = '\0';
  lua_settop(L, 1);
  return 1;
}


/* buffer.reset(self) - reset buffer to empty */
static int buffer_reset(lua_State *L) {
  return buffer_clear(L);
}


/* buffer.trim(self) - trim excess capacity */
static int buffer_trim(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  
  if (b->length < b->capacity && b->data) {
    char *new_data = (char *)realloc(b->data, b->length + 1);
    if (new_data) {
      b->data = new_data;
      b->capacity = b->length + 1;
    }
  }
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.reserve(self, capacity) - reserve capacity */
static int buffer_reserve(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  int capacity = (int)luaL_checkinteger(L, 2);
  
  if (capacity > b->capacity) {
    char *new_data = (char *)realloc(b->data, capacity);
    if (new_data) {
      b->data = new_data;
      b->capacity = capacity;
    }
  }
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.resize(self, length) - resize buffer */
static int buffer_resize(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  int length = (int)luaL_checkinteger(L, 2);
  
  if (length < 0)
    length = 0;
  if (length > MAX_CAPACITY)
    length = MAX_CAPACITY;
  
  if (length >= b->capacity) {
    char *new_data = (char *)realloc(b->data, length + 1);
    if (!new_data)
      return luaL_error(L, "out of memory");
    b->data = new_data;
    b->capacity = length + 1;
  }
  
  if (length > b->length) {
    memset(b->data + b->length, 0, length - b->length);
  }
  b->length = length;
  b->data[b->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer.length(self) - get length */
static int buffer_length(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  lua_pushinteger(L, b->length);
  return 1;
}


/* buffer.capacity(self) - get capacity */
static int buffer_capacity(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  lua_pushinteger(L, b->capacity);
  return 1;
}


/* buffer.available(self) - get available space */
static int buffer_available(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  lua_pushinteger(L, b->capacity - b->length - 1);
  return 1;
}


/* buffer.tostring(self) - convert to string */
static int buffer_tostring(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  lua_pushlstring(L, b->data, b->length);
  return 1;
}


/* __len metamethod */
static int buffer_len(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  lua_pushinteger(L, b->length);
  return 1;
}


/* __tostring metamethod */
static int buffer_tostring_meta(lua_State *L) {
  return buffer_tostring(L);
}


/* __concat metamethod */
static int buffer_concat(lua_State *L) {
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  
  for (int i = 1; i <= lua_gettop(L); i++) {
    if (lua_isuserdata(L, i) && lua_getmetatable(L, i)) {
      luaL_getmetatable(L, LUA_BUFFERLIBNAME);
      if (lua_rawequal(L, -1, -2)) {
        Buffer *buf = (Buffer *)lua_touserdata(L, i);
        luaL_addlstring(&b, buf->data, buf->length);
        lua_pop(L, 2);
        continue;
      }
      lua_pop(L, 2);
    }
    luaL_tostring(L, i);
    luaL_addvalue(&b);
  }
  
  luaL_pushresult(&b);
  return 1;
}


/* __gc metamethod */
static int buffer_gc(lua_State *L) {
  Buffer *b = (Buffer *)luaL_checkudata(L, 1, LUA_BUFFERLIBNAME);
  if (b->data) {
    free(b->data);
    b->data = NULL;
  }
  return 0;
}


static const luaL_Reg buffer_funcs[] = {
  {"new", buffer_newfunc},
  {"from", buffer_from},
  {"write", buffer_write},
  {"writef", buffer_writef},
  {"writeln", buffer_writeln},
  {"writechar", buffer_writechar},
  {"writei8", buffer_writei8},
  {"writei16", buffer_writei16},
  {"writei32", buffer_writei32},
  {"clear", buffer_clear},
  {"reset", buffer_reset},
  {"trim", buffer_trim},
  {"reserve", buffer_reserve},
  {"resize", buffer_resize},
  {"length", buffer_length},
  {"capacity", buffer_capacity},
  {"available", buffer_available},
  {"tostring", buffer_tostring},
  {NULL, NULL}
};

static const luaL_Reg buffer_metas[] = {
  {"__len", buffer_len},
  {"__tostring", buffer_tostring_meta},
  {"__concat", buffer_concat},
  {"__gc", buffer_gc},
  {NULL, NULL}
};


LUAMOD_API int luaopen_buffer(lua_State *L) {
  /* Create metatable */
  luaL_newmetatable(L, LUA_BUFFERLIBNAME);
  luaL_setfuncs(L, buffer_metas, 0);
  lua_pop(L, 1);
  
  /* Create library table */
  luaL_newlib(L, buffer_funcs);
  
  /* Set metatable for buffer userdata */
  lua_createtable(L, 0, 1);
  luaL_setfuncs(L, buffer_metas, 0);
  lua_setmetatable(L, -2);
  
  return 1;
}
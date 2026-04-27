/*
** $Id: lbufferlib.c $
** String buffer/builder library
** See Copyright Notice in lua.h
*/

#include <string.h>
#include <stdarg.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


#define BufferLIBNAME    "buffer"

/* default buffer capacity */
#define BUFFER_INITSIZE  256


/* Buffer userdata structure */
typedef struct Buffer {
  char *data;       /* buffer data */
  size_t capacity;  /* allocated size */
  size_t length;    /* current length */
} Buffer;


/* get Buffer from lua userdata */
static Buffer *getbuffer (lua_State *L) {
  return (Buffer *)luaL_checkudata(L, 1, BufferLIBNAME);
}


/* ensure buffer has at least n bytes free */
static void buffer_ensure (Buffer *B, size_t need) {
  if (B->capacity - B->length >= need) return;
  
  size_t newcap = B->capacity * 2;
  while (newcap - B->length < need) {
    newcap *= 2;
  }
  
  char *newdata = (char *)realloc(B->data, newcap);
  if (!newdata) {
    /* fallback: try exact size */
    newdata = (char *)realloc(B->data, B->length + need);
    if (!newdata) return;  /* out of memory */
    newcap = B->length + need;
  }
  
  B->data = newdata;
  B->capacity = newcap;
}


/* create new buffer */
static int buffer_new (lua_State *L) {
  Buffer *B = (Buffer *)lua_newuserdata(L, sizeof(Buffer));
  B->capacity = BUFFER_INITSIZE;
  B->length = 0;
  B->data = (char *)malloc(B->capacity);
  if (!B->data) {
    B->capacity = 0;
    return luaL_error(L, "out of memory");
  }
  B->data[0] = '\0';
  
  luaL_setmetatable(L, BufferLIBNAME);
  return 1;
}


/* buffer:write (string) -> self */
static int buffer_write (lua_State *L) {
  Buffer *B = getbuffer(L);
  size_t len;
  const char *s = luaL_checklstring(L, 2, &len);
  
  buffer_ensure(B, len + 1);
  memcpy(B->data + B->length, s, len);
  B->length += len;
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:writef (format, ...) -> self */
static int buffer_writef (lua_State *L) {
  Buffer *B = getbuffer(L);
  const char *fmt = luaL_checkstring(L, 2);
  
  /* first pass: calculate length */
  va_list ap1, ap2;
  va_start(ap1, fmt);
  va_copy(ap2, ap1);
  int len = vsnprintf(NULL, 0, fmt, ap1);
  va_end(ap1);
  
  if (len < 0) {
    va_end(ap2);
    return luaL_error(L, "invalid format string");
  }
  
  buffer_ensure(B, (size_t)len + 1);
  vsnprintf(B->data + B->length, B->capacity - B->length, fmt, ap2);
  va_end(ap2);
  
  B->length += (size_t)len;
  if (B->length >= B->capacity) {
    B->length = B->capacity - 1;
  }
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:writeln (string) -> self */
static int buffer_writeln (lua_State *L) {
  Buffer *B = getbuffer(L);
  size_t len;
  const char *s = luaL_optlstring(L, 2, "", &len);
  
  buffer_ensure(B, len + 2);  /* +1 for newline, +1 for null */
  memcpy(B->data + B->length, s, len);
  B->length += len;
  B->data[B->length++] = '\n';
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:writechar (char) -> self */
static int buffer_writechar (lua_State *L) {
  Buffer *B = getbuffer(L);
  int c = (int)luaL_checkinteger(L, 2);
  
  buffer_ensure(B, 2);
  B->data[B->length++] = (char)(c & 0xFF);
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:writei8 (n) -> self */
static int buffer_writei8 (lua_State *L) {
  Buffer *B = getbuffer(L);
  int n = (int)luaL_checkinteger(L, 2);
  
  buffer_ensure(B, 1);
  B->data[B->length++] = (char)(n & 0xFF);
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:writei16 (n) -> self */
static int buffer_writei16 (lua_State *L) {
  Buffer *B = getbuffer(L);
  int n = (int)luaL_checkinteger(L, 2);
  
  buffer_ensure(B, 2);
  B->data[B->length++] = (char)((n >> 8) & 0xFF);
  B->data[B->length++] = (char)(n & 0xFF);
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:writei32 (n) -> self */
static int buffer_writei32 (lua_State *L) {
  Buffer *B = getbuffer(L);
  lua_Integer n = luaL_checkinteger(L, 2);
  
  buffer_ensure(B, 4);
  B->data[B->length++] = (char)((n >> 24) & 0xFF);
  B->data[B->length++] = (char)((n >> 16) & 0xFF);
  B->data[B->length++] = (char)((n >> 8) & 0xFF);
  B->data[B->length++] = (char)(n & 0xFF);
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:clear () -> self */
static int buffer_clear (lua_State *L) {
  Buffer *B = getbuffer(L);
  B->length = 0;
  if (B->data) B->data[0] = '\0';
  lua_settop(L, 1);
  return 1;
}


/* buffer:reset () -> self (alias for clear) */
static int buffer_reset (lua_State *L) {
  return buffer_clear(L);
}


/* buffer:trim () -> self */
static int buffer_trim (lua_State *L) {
  Buffer *B = getbuffer(L);
  
  /* trim leading whitespace */
  size_t start = 0;
  while (start < B->length && 
         (B->data[start] == ' ' || B->data[start] == '\t' || 
          B->data[start] == '\n' || B->data[start] == '\r')) {
    start++;
  }
  
  /* trim trailing whitespace */
  size_t end = B->length;
  while (end > start && 
         (B->data[end-1] == ' ' || B->data[end-1] == '\t' || 
          B->data[end-1] == '\n' || B->data[end-1] == '\r')) {
    end--;
  }
  
  if (start > 0 || end < B->length) {
    memmove(B->data, B->data + start, end - start);
    B->length = end - start;
    B->data[B->length] = '\0';
  }
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:reserve (size) -> self */
static int buffer_reserve (lua_State *L) {
  Buffer *B = getbuffer(L);
  size_t newcap = (size_t)luaL_checkinteger(L, 2);
  
  if (newcap > B->capacity) {
    char *newdata = (char *)realloc(B->data, newcap);
    if (!newdata) {
      return luaL_error(L, "out of memory");
    }
    B->data = newdata;
    B->capacity = newcap;
    B->data[B->length] = '\0';
  }
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:resize (size) -> self */
static int buffer_resize (lua_State *L) {
  Buffer *B = getbuffer(L);
  size_t newlen = (size_t)luaL_checkinteger(L, 2);
  int fill = (int)luaL_optinteger(L, 3, 0);
  
  if (newlen > B->capacity) {
    char *newdata = (char *)realloc(B->data, newlen + 1);
    if (!newdata) {
      return luaL_error(L, "out of memory");
    }
    B->data = newdata;
    B->capacity = newlen + 1;
  }
  
  if (newlen > B->length && fill != 0) {
    memset(B->data + B->length, fill, newlen - B->length);
  }
  
  B->length = newlen;
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:length () -> n */
static int buffer_length (lua_State *L) {
  Buffer *B = getbuffer(L);
  lua_pushinteger(L, (lua_Integer)B->length);
  return 1;
}


/* buffer:capacity () -> n */
static int buffer_capacity (lua_State *L) {
  Buffer *B = getbuffer(L);
  lua_pushinteger(L, (lua_Integer)B->capacity);
  return 1;
}


/* buffer:available () -> n */
static int buffer_available (lua_State *L) {
  Buffer *B = getbuffer(L);
  lua_pushinteger(L, (lua_Integer)(B->capacity - B->length));
  return 1;
}


/* buffer:tostring () -> string */
static int buffer_tostring (lua_State *L) {
  Buffer *B = getbuffer(L);
  lua_pushlstring(L, B->data, B->length);
  return 1;
}


/* buffer:__tostring metamethod */
static int buffer_tostring_meta (lua_State *L) {
  return buffer_tostring(L);
}


/* buffer:__len metamethod */
static int buffer_len_meta (lua_State *L) {
  return buffer_length(L);
}


/* buffer:__concat metamethod */
static int buffer_concat_meta (lua_State *L) {
  Buffer *B = getbuffer(L);
  const char *s = luaL_checkstring(L, 2);
  size_t len = lua_rawlen(L, 2);
  
  buffer_ensure(B, len + 1);
  memcpy(B->data + B->length, s, len);
  B->length += len;
  B->data[B->length] = '\0';
  
  lua_settop(L, 1);
  return 1;
}


/* buffer:__gc garbage collector */
static int buffer_gc (lua_State *L) {
  Buffer *B = (Buffer *)luaL_testudata(L, 1, BufferLIBNAME);
  if (B && B->data) {
    free(B->data);
    B->data = NULL;
    B->capacity = 0;
    B->length = 0;
  }
  return 0;
}


/* buffer.new ([size]) -> buffer */
static int buffer_newfunc (lua_State *L) {
  return buffer_new(L);
}


/* buffer.from (string) -> buffer */
static int buffer_from (lua_State *L) {
  buffer_new(L);
  Buffer *B = getbuffer(L);
  size_t len;
  const char *s = luaL_checklstring(L, 2, &len);
  
  buffer_ensure(B, len + 1);
  memcpy(B->data, s, len);
  B->length = len;
  B->data[B->length] = '\0';
  
  return 1;
}


/* buffer.concat (buf1, buf2, ...) -> string */
static int buffer_concat (lua_State *L) {
  size_t total = 0;
  int n = lua_gettop(L);
  
  /* calculate total length */
  for (int i = 1; i <= n; i++) {
    if (lua_isuserdata(L, i)) {
      Buffer *B = (Buffer *)luaL_testudata(L, i, BufferLIBNAME);
      if (B) {
        total += B->length;
        continue;
      }
    }
    size_t len;
    luaL_checklstring(L, i, &len);
    total += len;
  }
  
  char *result = (char *)malloc(total + 1);
  if (!result) {
    return luaL_error(L, "out of memory");
  }
  
  char *pos = result;
  for (int i = 1; i <= n; i++) {
    if (lua_isuserdata(L, i)) {
      Buffer *B = (Buffer *)luaL_testudata(L, i, BufferLIBNAME);
      if (B && B->data) {
        memcpy(pos, B->data, B->length);
        pos += B->length;
        continue;
      }
    }
    size_t len;
    const char *s = lua_tolstring(L, i, &len);
    if (s) {
      memcpy(pos, s, len);
      pos += len;
    }
  }
  *pos = '\0';
  
  lua_pushlstring(L, result, total);
  free(result);
  return 1;
}


/* buffer.join (separator, buf1, buf2, ...) -> string */
static int buffer_join (lua_State *L) {
  size_t seplen;
  const char *sep = luaL_checklstring(L, 1, &seplen);
  int n = lua_gettop(L) - 1;
  
  if (n == 0) {
    lua_pushliteral(L, "");
    return 1;
  }
  
  /* calculate total length */
  size_t total = seplen * (n - 1);
  for (int i = 2; i <= n + 1; i++) {
    if (lua_isuserdata(L, i)) {
      Buffer *B = (Buffer *)luaL_testudata(L, i, BufferLIBNAME);
      if (B) {
        total += B->length;
        continue;
      }
    }
    size_t len;
    luaL_checklstring(L, i, &len);
    total += len;
  }
  
  char *result = (char *)malloc(total + 1);
  if (!result) {
    return luaL_error(L, "out of memory");
  }
  
  char *pos = result;
  for (int i = 2; i <= n + 1; i++) {
    if (i > 2) {
      memcpy(pos, sep, seplen);
      pos += seplen;
    }
    if (lua_isuserdata(L, i)) {
      Buffer *B = (Buffer *)luaL_testudata(L, i, BufferLIBNAME);
      if (B && B->data) {
        memcpy(pos, B->data, B->length);
        pos += B->length;
        continue;
      }
    }
    size_t len;
    const char *s = lua_tolstring(L, i, &len);
    if (s) {
      memcpy(pos, s, len);
      pos += len;
    }
  }
  *pos = '\0';
  
  lua_pushlstring(L, result, total);
  free(result);
  return 1;
}


static const luaL_Reg buffer_funcs[] = {
  {"new", buffer_newfunc},
  {"from", buffer_from},
  {"concat", buffer_concat},
  {"join", buffer_join},
  {NULL, NULL}
};


static const luaL_Reg buffer_methods[] = {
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
  {"__len", buffer_len_meta},
  {"__concat", buffer_concat_meta},
  {"__gc", buffer_gc},
  {"__tostring", buffer_tostring_meta},
  {NULL, NULL}
};


LUAMOD_API int luaopen_buffer (lua_State *L) {
  /* create buffer metatable */
  luaL_newmetatable(L, BufferLIBNAME);
  luaL_setfuncs(L, buffer_methods);
  
  /* buffer metatable.__index = buffer metatable */
  lua_pushvalue(L, -1);
  lua_setfield(L, -2, "__index");
  
  /* create buffer library table */
  luaL_newlib(L, buffer_funcs);
  
  /* set buffer metatable for buffer library table */
  lua_createtable(L, 0, 1);
  lua_pushcfunction(L, buffer_newfunc);
  lua_setfield(L, -2, "__call");
  lua_setmetatable(L, -2);
  
  return 1;
}
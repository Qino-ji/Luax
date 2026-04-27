/*
** $Id: ljsolib.c $
** JSON encoding/decoding library
** See Copyright Notice in lua.h
*/

#include <string.h>
#include <ctype.h>
#include <math.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


#define JSONLIBNAME      "json"


/* JSON encoder state */
typedef struct JSONEncoder {
  lua_State *L;
  char *buffer;
  size_t capacity;
  size_t length;
  int indent;
  int pretty;        /* pretty print flag */
  int escapeunicode; /* escape unicode flag */
  int naninf;        /* allow NaN/Infinity */
} JSONEncoder;


/* ensure buffer has space */
static void json_ensure (JSONEncoder *E, size_t need) {
  if (E->capacity - E->length >= need) return;
  
  size_t newcap = E->capacity * 2;
  while (newcap - E->length < need) {
    newcap *= 2;
  }
  
  char *newbuffer = (char *)realloc(E->buffer, newcap);
  if (!newbuffer) {
    /* fallback: try exact size */
    newbuffer = (char *)realloc(E->buffer, E->length + need);
    if (!newbuffer) return;
    newcap = E->length + need;
  }
  
  E->buffer = newbuffer;
  E->capacity = newcap;
}


/* append string to buffer */
static void json_append (JSONEncoder *E, const char *s, size_t len) {
  json_ensure(E, len + 1);
  memcpy(E->buffer + E->length, s, len);
  E->length += len;
  E->buffer[E->length] = '\0';
}


/* append character to buffer */
static void json_append_char (JSONEncoder *E, char c) {
  json_ensure(E, 2);
  E->buffer[E->length++] = c;
  E->buffer[E->length] = '\0';
}


/* escape a string for JSON */
static void json_escape_string (JSONEncoder *E, const char *s, size_t len) {
  json_append_char(E, '"');
  
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    
    switch (c) {
      case '"':  json_append(E, "\\\"", 2); break;
      case '\\': json_append(E, "\\\\", 2); break;
      case '\b': json_append(E, "\\b", 2); break;
      case '\f': json_append(E, "\\f", 2); break;
      case '\n': json_append(E, "\\n", 2); break;
      case '\r': json_append(E, "\\r", 2); break;
      case '\t': json_append(E, "\\t", 2); break;
      default:
        if (c < 32) {
          /* control character - escape as \u00XX */
          char buf[7];
          sprintf(buf, "\\u%04X", c);
          json_append(E, buf, 6);
        } else if (c >= 127 && E->escapeunicode) {
          /* non-ASCII - escape as \uXXXX */
          char buf[7];
          sprintf(buf, "\\u%04X", c);
          json_append(E, buf, 6);
        } else {
          json_append_char(E, (char)c);
        }
        break;
    }
  }
  
  json_append_char(E, '"');
}


/* encode a Lua value to JSON */
static int json_encode_value (JSONEncoder *E, int index, int depth);

/* encode array (list) */
static void json_encode_array (JSONEncoder *E, lua_State *L, int idx, int depth) {
  json_append_char(E, '[');
  
  int n = (int)lua_rawlen(L, idx);
  if (n > 0 && E->pretty) {
    E->indent++;
    json_append_char(E, '\n');
    for (int i = 0; i < E->indent; i++) json_append_char(E, ' ');
  }
  
  for (int i = 1; i <= n; i++) {
    if (i > 1) {
      json_append_char(E, ',');
      if (E->pretty) json_append_char(E, ' ');
    }
    if (E->pretty && i == 1) {
      for (int j = 0; j < E->indent; j++) json_append_char(E, ' ');
    }
    lua_geti(L, idx, i);
    json_encode_value(E, -1, depth + 1);
    lua_pop(L, 1);
  }
  
  if (E->pretty) {
    E->indent--;
    json_append_char(E, '\n');
    for (int i = 0; i < E->indent; i++) json_append_char(E, ' ');
  }
  
  json_append_char(E, ']');
}


/* encode object (dictionary) */
static void json_encode_object (JSONEncoder *E, lua_State *L, int idx, int depth) {
  json_append_char(E, '{');
  
  /* iterate over table */
  int first = 1;
  lua_pushnil(L);
  while (lua_next(L, idx) != 0) {
    /* check if key is string */
    if (lua_type(L, -2) != LUA_TSTRING) {
      lua_pop(L, 1);
      continue;
    }
    
    if (!first) {
      json_append_char(E, ',');
      if (E->pretty) json_append_char(E, ' ');
    }
    first = 0;
    
    if (E->pretty) {
      json_append_char(E, '\n');
      for (int i = 0; i < E->indent; i++) json_append_char(E, ' ');
    }
    
    /* key */
    size_t keylen;
    const char *key = lua_tolstring(L, -2, &keylen);
    json_escape_string(E, key, keylen);
    
    json_append_char(E, ':');
    if (E->pretty) json_append_char(E, ' ');
    
    /* value */
    json_encode_value(E, -1, depth + 1);
    
    lua_pop(L, 1);
  }
  
  if (E->pretty) {
    json_append_char(E, '\n');
    for (int i = 0; i < E->indent; i++) json_append_char(E, ' ');
  }
  
  json_append_char(E, '}');
}


/* encode a single value */
static int json_encode_value (JSONEncoder *E, int index, int depth) {
  lua_State *L = E->L;
  int type = lua_type(L, index);
  
  switch (type) {
    case LUA_TNIL:
      json_append(E, "null", 4);
      break;
      
    case LUA_TBOOLEAN:
      json_append(E, lua_toboolean(L, index) ? "true" : "false", 
                  lua_toboolean(L, index) ? 4 : 5);
      break;
      
    case LUA_TNUMBER: {
      lua_Number n = lua_tonumber(L, index);
      
      /* check for NaN */
      if (isnan(n)) {
        if (E->naninf) {
          json_append(E, "null", 4);  /* NaN -> null */
        } else {
          return luaL_error(L, "attempt to encode NaN");
        }
        break;
      }
      
      /* check for Infinity */
      if (isinf(n)) {
        if (E->naninf) {
          json_append(E, n > 0 ? "null" : "null", 4);  /* Infinity -> null */
        } else {
          return luaL_error(L, "attempt to encode Infinity");
        }
        break;
      }
      
      /* format number */
      char buf[64];
      int len = sprintf(buf, "%.17g", (double)n);
      json_append(E, buf, (size_t)len);
      break;
    }
      
    case LUA_TSTRING: {
      size_t len;
      const char *s = lua_tolstring(L, index, &len);
      json_escape_string(E, s, len);
      break;
    }
      
    case LUA_TTABLE: {
      /* check if array or object */
      int isarray = 1;
      lua_Integer n = (lua_Integer)lua_rawlen(L, index);
      
      if (n == 0) {
        /* check if has any keys */
        lua_pushnil(L);
        if (lua_next(L, index) != 0) {
          isarray = 0;
          lua_pop(L, 2);
        }
      } else {
        /* check if sequential keys 1..n */
        for (lua_Integer i = 1; i <= n; i++) {
          lua_geti(L, index, i);
          if (lua_isnil(L, -1)) {
            isarray = 0;
            lua_pop(L, 1);
            break;
          }
          lua_pop(L, 1);
        }
      }
      
      if (isarray) {
        json_encode_array(E, L, index, depth);
      } else {
        json_encode_object(E, L, index, depth);
      }
      break;
    }
      
    default:
      return luaL_error(L, "unsupported type: %s", lua_typename(L, type));
  }
  
  return 0;
}


/* json.encode (value [, pretty]) -> string */
static int json_encode (lua_State *L) {
  int pretty = lua_isnoneornil(L, 2) ? 0 : lua_toboolean(L, 2);
  
  JSONEncoder E;
  E.L = L;
  E.capacity = 256;
  E.length = 0;
  E.indent = 0;
  E.pretty = pretty;
  E.escapeunicode = 1;
  E.naninf = 0;
  E.buffer = (char *)malloc(E.capacity);
  if (!E.buffer) {
    return luaL_error(L, "out of memory");
  }
  E.buffer[0] = '\0';
  
  int err = json_encode_value(&E, 1, 0);
  if (err) {
    free(E.buffer);
    return err;
  }
  
  lua_pushlstring(L, E.buffer, E.length);
  free(E.buffer);
  return 1;
}


/* json.encode_pretty (value) -> string */
static int json_encode_pretty (lua_State *L) {
  lua_pushboolean(L, 1);
  lua_insert(L, 2);
  return json_encode(L);
}


/* JSON decoder state */
typedef struct JSONDecoder {
  const char *s;
  size_t len;
  size_t pos;
  lua_State *L;
} JSONDecoder;


/* skip whitespace */
static void json_skip_whitespace (JSONDecoder *D) {
  while (D->pos < D->len && isspace((unsigned char)D->s[D->pos])) {
    D->pos++;
  }
}


/* peek at current character */
static char json_peek (JSONDecoder *D) {
  if (D->pos >= D->len) return '\0';
  return D->s[D->pos];
}


/* get current character and advance */
static char json_get (JSONDecoder *D) {
  if (D->pos >= D->len) return '\0';
  return D->s[D->pos++];
}


/* parse JSON value */
static int json_parse_value (JSONDecoder *D);


/* parse JSON string */
static int json_parse_string (JSONDecoder *D) {
  if (json_get(D) != '"') {
    return luaL_error(D->L, "expected string at position %zu", D->pos);
  }
  
  luaL_Buffer b;
  luaL_buffinit(D->L, &b);
  
  while (D->pos < D->len) {
    char c = json_get(D);
    
    if (c == '"') {
      break;
    }
    
    if (c == '\\') {
      c = json_get(D);
      switch (c) {
        case '"':  luaL_addchar(&b, '"'); break;
        case '\\': luaL_addchar(&b, '\\'); break;
        case 'b':  luaL_addchar(&b, '\b'); break;
        case 'f':  luaL_addchar(&b, '\f'); break;
        case 'n':  luaL_addchar(&b, '\n'); break;
        case 'r':  luaL_addchar(&b, '\r'); break;
        case 't':  luaL_addchar(&b, '\t'); break;
        case 'u': {
          /* unicode escape \uXXXX */
          char buf[5];
          if (D->pos + 4 > D->len) {
            return luaL_error(D->L, "incomplete unicode escape");
          }
          memcpy(buf, D->s + D->pos, 4);
          buf[4] = '\0';
          D->pos += 4;
          
          unsigned int codepoint;
          if (sscanf(buf, "%04X", &codepoint) != 1) {
            return luaL_error(D->L, "invalid unicode escape");
          }
          
          /* UTF-8 encode */
          if (codepoint < 0x80) {
            luaL_addchar(&b, (char)codepoint);
          } else if (codepoint < 0x800) {
            luaL_addchar(&b, (char)(0xC0 | (codepoint >> 6)));
            luaL_addchar(&b, (char)(0x80 | (codepoint & 0x3F)));
          } else if (codepoint < 0x10000) {
            luaL_addchar(&b, (char)(0xE0 | (codepoint >> 12)));
            luaL_addchar(&b, (char)(0x80 | ((codepoint >> 6) & 0x3F)));
            luaL_addchar(&b, (char)(0x80 | (codepoint & 0x3F)));
          } else {
            luaL_addchar(&b, (char)(0xF0 | (codepoint >> 18)));
            luaL_addchar(&b, (char)(0x80 | ((codepoint >> 12) & 0x3F)));
            luaL_addchar(&b, (char)(0x80 | ((codepoint >> 6) & 0x3F)));
            luaL_addchar(&b, (char)(0x80 | (codepoint & 0x3F)));
          }
          break;
        }
        default:
          return luaL_error(D->L, "invalid escape sequence at position %zu", D->pos);
      }
    } else if ((unsigned char)c < 32) {
      return luaL_error(D->L, "invalid control character at position %zu", D->pos);
    } else {
      luaL_addchar(&b, c);
    }
  }
  
  luaL_pushresult(&b);
  return 1;
}


/* parse JSON number */
static int json_parse_number (JSONDecoder *D) {
  const char *start = D->s + D->pos;
  
  /* check for negative */
  if (*start == '-') {
    D->pos++;
  }
  
  /* integer part */
  while (D->pos < D->len && isdigit((unsigned char)D->s[D->pos])) {
    D->pos++;
  }
  
  /* fractional part */
  if (D->pos < D->len && D->s[D->pos] == '.') {
    D->pos++;
    while (D->pos < D->len && isdigit((unsigned char)D->s[D->pos])) {
      D->pos++;
    }
  }
  
  /* exponent part */
  if (D->pos < D->len && (D->s[D->pos] == 'e' || D->s[D->pos] == 'E')) {
    D->pos++;
    if (D->pos < D->len && (D->s[D->pos] == '+' || D->s[D->pos] == '-')) {
      D->pos++;
    }
    while (D->pos < D->len && isdigit((unsigned char)D->s[D->pos])) {
      D->pos++;
    }
  }
  
  /* parse the number */
  size_t len = (size_t)(D->s + D->pos - start);
  char *buf = (char *)malloc(len + 1);
  if (!buf) {
    return luaL_error(D->L, "out of memory");
  }
  memcpy(buf, start, len);
  buf[len] = '\0';
  
  /* check if integer or float */
  if (strchr(buf, '.') || strchr(buf, 'e') || strchr(buf, 'E')) {
    lua_Number n = luaL_str2num(buf, NULL);
    lua_pushnumber(D->L, n);
  } else {
    lua_Integer n = 0;
    sscanf(buf, "%lld", &n);
    lua_pushinteger(D->L, n);
  }
  
  free(buf);
  return 1;
}


/* parse JSON array */
static int json_parse_array (JSONDecoder *D) {
  if (json_get(D) != '[') {
    return luaL_error(D->L, "expected '[' at position %zu", D->pos);
  }
  
  json_skip_whitespace(D);
  
  lua_createtable(D->L, 0, 0);
  int index = 1;
  
  if (json_peek(D) == ']') {
    json_get(D);
    return 1;
  }
  
  while (1) {
    json_skip_whitespace(D);
    
    if (json_parse_value(D) != 1) {
      return luaL_error(D->L, "error parsing array at position %zu", D->pos);
    }
    
    lua_seti(D->L, -2, index++);
    
    json_skip_whitespace(D);
    char c = json_get(D);
    
    if (c == ']') {
      break;
    }
    
    if (c != ',') {
      return luaL_error(D->L, "expected ',' or ']' at position %zu", D->pos);
    }
  }
  
  return 1;
}


/* parse JSON object */
static int json_parse_object (JSONDecoder *D) {
  if (json_get(D) != '{') {
    return luaL_error(D->L, "expected '{' at position %zu", D->pos);
  }
  
  json_skip_whitespace(D);
  
  lua_createtable(D->L, 0, 0);
  
  if (json_peek(D) == '}') {
    json_get(D);
    return 1;
  }
  
  while (1) {
    json_skip_whitespace(D);
    
    /* parse key */
    if (json_peek(D) != '"') {
      return luaL_error(D->L, "expected string key at position %zu", D->pos);
    }
    
    if (json_parse_string(D) != 1) {
      return luaL_error(D->L, "error parsing object key at position %zu", D->pos);
    }
    
    json_skip_whitespace(D);
    
    /* colon */
    if (json_get(D) != ':') {
      return luaL_error(D->L, "expected ':' at position %zu", D->pos);
    }
    
    json_skip_whitespace(D);
    
    /* parse value */
    if (json_parse_value(D) != 1) {
      return luaL_error(D->L, "error parsing object value at position %zu", D->pos);
    }
    
    /* set table key-value */
    lua_settable(D->L, -3);
    
    json_skip_whitespace(D);
    char c = json_get(D);
    
    if (c == '}') {
      break;
    }
    
    if (c != ',') {
      return luaL_error(D->L, "expected ',' or '}' at position %zu", D->pos);
    }
  }
  
  return 1;
}


/* parse JSON value */
static int json_parse_value (JSONDecoder *D) {
  json_skip_whitespace(D);
  
  char c = json_peek(D);
  
  switch (c) {
    case '"':
      return json_parse_string(D);
      
    case '[':
      return json_parse_array(D);
      
    case '{':
      return json_parse_object(D);
      
    case 't':
      if (D->pos + 4 <= D->len && strncmp(D->s + D->pos, "true", 4) == 0) {
        D->pos += 4;
        lua_pushboolean(D->L, 1);
        return 1;
      }
      return luaL_error(D->L, "invalid token at position %zu", D->pos);
      
    case 'f':
      if (D->pos + 5 <= D->len && strncmp(D->s + D->pos, "false", 5) == 0) {
        D->pos += 5;
        lua_pushboolean(D->L, 0);
        return 1;
      }
      return luaL_error(D->L, "invalid token at position %zu", D->pos);
      
    case 'n':
      if (D->pos + 4 <= D->len && strncmp(D->s + D->pos, "null", 4) == 0) {
        D->pos += 4;
        lua_pushnil(D->L);
        return 1;
      }
      return luaL_error(D->L, "invalid token at position %zu", D->pos);
      
    case '-':
    case '0': case '1': case '2': case '3': case '4':
    case '5': case '6': case '7': case '8': case '9':
      return json_parse_number(D);
      
    default:
      return luaL_error(D->L, "unexpected character '%c' at position %zu", c, D->pos);
  }
}


/* json.decode (string) -> value */
static int json_decode (lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  
  JSONDecoder D;
  D.s = s;
  D.len = len;
  D.pos = 0;
  D.L = L;
  
  int result = json_parse_value(&D);
  if (result != 1) {
    return result;
  }
  
  /* check for trailing content */
  json_skip_whitespace(&D);
  if (D.pos < D.len) {
    return luaL_error(L, "trailing content after JSON at position %zu", D.pos);
  }
  
  return 1;
}


/* json.decode_safe (string) -> value or nil, error */
static int json_decode_safe (lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  
  JSONDecoder D;
  D.s = s;
  D.len = len;
  D.pos = 0;
  D.L = L;
  
  int result = json_parse_value(&D);
  if (result != 1) {
    lua_pushnil(L);
    lua_insert(L, -2);
    return 2;
  }
  
  /* check for trailing content */
  json_skip_whitespace(&D);
  if (D.pos < D.len) {
    lua_pushnil(L);
    lua_pushfstring(L, "trailing content after JSON at position %zu", D.pos);
    return 2;
  }
  
  return 1;
}


/* json.null - null value marker */
static int json_null (lua_State *L) {
  lua_pushnil(L);
  return 1;
}


/* json.isnull (value) -> bool */
static int json_isnull (lua_State *L) {
  lua_pushboolean(L, lua_isnil(L, 1));
  return 1;
}


static const luaL_Reg json_funcs[] = {
  {"encode", json_encode},
  {"encode_pretty", json_encode_pretty},
  {"decode", json_decode},
  {"decode_safe", json_decode_safe},
  {"null", json_null},
  {"isnull", json_isnull},
  {NULL, NULL}
};


LUAMOD_API int luaopen_json (lua_State *L) {
  luaL_newlib(L, json_funcs);
  
  /* version info */
  lua_pushstring(L, "1.0");
  lua_setfield(L, -2, "_VERSION");
  
  /* null sentinel */
  lua_pushnil(L);
  lua_setfield(L, -2, "null");
  
  return 1;
}
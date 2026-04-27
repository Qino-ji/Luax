/*
** ljsolib.c
** JSON Encoding/Decoding Library
** UTF-8 aware JSON parser and serializer
*/

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"


/* JSON null userdata */
typedef struct {
  int dummy;  /* placeholder */
} JsonNull;


/* Forward declarations */
static void json_encode_value(lua_State *L, luaL_Buffer *b, int indent, int pretty);
static void json_encode_string(lua_State *L, luaL_Buffer *b, const char *s, size_t len);


/* Check if character is JSON whitespace */
static int is_json_whitespace(char c) {
  return (c == ' ' || c == '\t' || c == '\n' || c == '\r');
}


/* Skip JSON whitespace */
static const char *skip_whitespace(const char *p) {
  while (*p && is_json_whitespace(*p))
    p++;
  return p;
}


/* Check if string starts with UTF-8 BOM */
static int has_utf8_bom(const char *p) {
  return ((unsigned char)p[0] == 0xEF &&
          (unsigned char)p[1] == 0xBB &&
          (unsigned char)p[2] == 0xBF);
}


/* Encode Unicode code point as UTF-8 */
static void encode_utf8(luaL_Buffer *b, int cp) {
  if (cp < 0x80) {
    luaL_addchar(b, (char)cp);
  } else if (cp < 0x800) {
    luaL_addchar(b, (char)(0xC0 | (cp >> 6)));
    luaL_addchar(b, (char)(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    luaL_addchar(b, (char)(0xE0 | (cp >> 12)));
    luaL_addchar(b, (char)(0x80 | ((cp >> 6) & 0x3F)));
    luaL_addchar(b, (char)(0x80 | (cp & 0x3F)));
  } else if (cp < 0x110000) {
    luaL_addchar(b, (char)(0xF0 | (cp >> 18)));
    luaL_addchar(b, (char)(0x80 | ((cp >> 12) & 0x3F)));
    luaL_addchar(b, (char)(0x80 | ((cp >> 6) & 0x3F)));
    luaL_addchar(b, (char)(0x80 | (cp & 0x3F)));
  }
}


/* Decode UTF-8 sequence, returns code point and advances p */
static int decode_utf8(const char **p) {
  const char *s = *p;
  int cp;
  int len;
  
  if ((unsigned char)s[0] < 0x80) {
    cp = s[0];
    len = 1;
  } else if ((unsigned char)s[0] < 0xE0) {
    cp = (s[0] & 0x1F) << 6 | (s[1] & 0x3F);
    len = 2;
  } else if ((unsigned char)s[0] < 0xF0) {
    cp = (s[0] & 0x0F) << 12 | (s[1] & 0x3F) << 6 | (s[2] & 0x3F);
    len = 3;
  } else {
    cp = (s[0] & 0x07) << 18 | (s[1] & 0x3F) << 12 | 
         (s[2] & 0x3F) << 6 | (s[3] & 0x3F);
    len = 4;
  }
  
  *p += len;
  return cp;
}


/* Escape JSON string */
static void json_encode_string(lua_State *L, luaL_Buffer *b, const char *s, size_t len) {
  luaL_addchar(b, '"');
  
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    
    switch (c) {
      case '"':  luaL_addstring(b, "\\\""); break;
      case '\\': luaL_addstring(b, "\\\\"); break;
      case '\b': luaL_addstring(b, "\\b"); break;
      case '\f': luaL_addstring(b, "\\f"); break;
      case '\n': luaL_addstring(b, "\\n"); break;
      case '\r': luaL_addstring(b, "\\r"); break;
      case '\t': luaL_addstring(b, "\\t"); break;
      default:
        if (c < 32) {
          /* Control characters as \uXXXX */
          char buf[8];
          sprintf(buf, "\\u%04X", c);
          luaL_addstring(b, buf);
        } else if (c >= 0x80) {
          /* UTF-8 sequence */
          const char *p = s + i;
          int cp = decode_utf8(&p);
          encode_utf8(b, cp);
          i += p - (s + i) - 1;
        } else {
          luaL_addchar(b, (char)c);
        }
        break;
    }
  }
  
  luaL_addchar(b, '"');
}


/* Encode a Lua value to JSON */
static void json_encode_value(lua_State *L, luaL_Buffer *b, int indent, int pretty) {
  switch (lua_type(L, -1)) {
    case LUA_TNIL:
      luaL_addstring(b, "null");
      break;
      
    case LUA_TBOOLEAN:
      luaL_addstring(b, lua_toboolean(L, -1) ? "true" : "false");
      break;
      
    case LUA_TNUMBER: {
      if (lua_isinteger(L, -1)) {
        lua_Integer n = lua_tointeger(L, -1);
        char buf[32];
        sprintf(buf, LUA_INTEGER_FMT, n);
        luaL_addstring(b, buf);
      } else {
        char buf[64];
        double n = lua_tonumber(L, -1);
        sprintf(buf, "%.17g", n);
        luaL_addstring(b, buf);
      }
      break;
    }
      
    case LUA_TSTRING: {
      size_t len;
      const char *s = lua_tolstring(L, -1, &len);
      json_encode_string(L, b, s, len);
      break;
    }
      
    case LUA_TTABLE: {
      /* Check for array vs object */
      int is_array = 1;
      int has_keys = 0;
      lua_Integer n = 0;
      
      /* Check if it's an array (sequential numeric keys starting at 1) */
      lua_pushnil(L);
      while (lua_next(L, -2)) {
        if (lua_type(L, -2) == LUA_TNUMBER) {
          lua_Integer key = lua_tointeger(L, -2);
          if (key > 0 && key <= 1000000) {
            if (key > n) n = key;
          } else {
            is_array = 0;
          }
        } else {
          is_array = 0;
          has_keys = 1;
        }
        lua_pop(L, 1);
      }
      
      /* Check for sparse array */
      if (is_array && n > 0) {
        for (lua_Integer i = 1; i <= n; i++) {
          lua_pushinteger(L, i);
          lua_gettable(L, -2);
          if (lua_isnil(L, -1)) {
            is_array = 0;
            break;
          }
          lua_pop(L, 1);
        }
      }
      
      if (is_array && n > 0) {
        /* Array */
        luaL_addchar(b, '[');
        if (pretty) luaL_addchar(b, '\n');
        
        for (lua_Integer i = 1; i <= n; i++) {
          if (i > 1) {
            luaL_addchar(b, ',');
            if (pretty) luaL_addchar(b, ' ');
          }
          if (pretty) {
            for (int j = 0; j < indent + 2; j++) luaL_addchar(b, ' ');
          }
          lua_pushinteger(L, i);
          lua_gettable(L, -2);
          json_encode_value(L, b, indent + 2, pretty);
          lua_pop(L, 1);
        }
        
        if (pretty) {
          luaL_addchar(b, '\n');
          for (int j = 0; j < indent; j++) luaL_addchar(b, ' ');
        }
        luaL_addchar(b, ']');
      } else {
        /* Object */
        luaL_addchar(b, '{');
        if (pretty) luaL_addchar(b, '\n');
        
        int first = 1;
        lua_pushnil(L);
        while (lua_next(L, -2)) {
          if (!first) {
            luaL_addchar(b, ',');
            if (pretty) luaL_addchar(b, ' ');
          }
          first = 0;
          
          if (pretty) {
            for (int j = 0; j < indent + 2; j++) luaL_addchar(b, ' ');
          }
          
          /* Key */
          switch (lua_type(L, -2)) {
            case LUA_TSTRING: {
              size_t len;
              const char *s = lua_tolstring(L, -2, &len);
              json_encode_string(L, b, s, len);
              break;
            }
            case LUA_TNUMBER: {
              char buf[32];
              if (lua_isinteger(L, -2)) {
                sprintf(buf, LUA_INTEGER_FMT, lua_tointeger(L, -2));
              } else {
                sprintf(buf, "%.17g", lua_tonumber(L, -2));
              }
              json_encode_string(L, b, buf, strlen(buf));
              break;
            }
            default:
              luaL_addstring(b, "\"\"");
              break;
          }
          
          luaL_addchar(b, ':');
          if (pretty) luaL_addchar(b, ' ');
          
          /* Value */
          json_encode_value(L, b, indent + 2, pretty);
          lua_pop(L, 1);
        }
        
        if (pretty) {
          luaL_addchar(b, '\n');
          for (int j = 0; j < indent; j++) luaL_addchar(b, ' ');
        }
        luaL_addchar(b, '}');
      }
      break;
    }
      
    default:
      /* For other types, return null */
      luaL_addstring(b, "null");
      break;
  }
}


/* json.encode(value) - encode Lua value to JSON string */
static int json_encode(lua_State *L) {
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  json_encode_value(L, &b, 0, 0);
  luaL_pushresult(&b);
  return 1;
}


/* json.encode_pretty(value) - encode with pretty printing */
static int json_encode_pretty(lua_State *L) {
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  json_encode_value(L, &b, 0, 1);
  luaL_pushresult(&b);
  return 1;
}


/* Parse JSON string (internal) */
static const char *json_parse_value(lua_State *L, const char *p, int *has_error);


/* Parse JSON string */
static const char *json_parse_string(lua_State *L, const char *p) {
  if (*p != '"')
    return NULL;
  p++;
  
  luaL_Buffer b;
  luaL_buffinit(L, &b);
  
  while (*p && *p != '"') {
    if (*p == '\\') {
      p++;
      switch (*p) {
        case '"':  luaL_addchar(b, '"'); p++; break;
        case '\\': luaL_addchar(b, '\\'); p++; break;
        case 'b':  luaL_addchar(b, '\b'); p++; break;
        case 'f':  luaL_addchar(b, '\f'); p++; break;
        case 'n':  luaL_addchar(b, '\n'); p++; break;
        case 'r':  luaL_addchar(b, '\r'); p++; break;
        case 't':  luaL_addchar(b, '\t'); p++; break;
        case 'u': {
          /* Unicode escape \uXXXX */
          p++;
          int cp = 0;
          for (int i = 0; i < 4; i++) {
            if (*p >= '0' && *p <= '9')
              cp = cp * 16 + (*p - '0');
            else if (*p >= 'A' && *p <= 'F')
              cp = cp * 16 + (*p - 'A' + 10);
            else if (*p >= 'a' && *p <= 'f')
              cp = cp * 16 + (*p - 'a' + 10);
            else
              return NULL;
            p++;
          }
          encode_utf8(&b, cp);
          break;
        }
        default:
          return NULL;
      }
    } else if ((unsigned char)*p >= 0x80) {
      /* UTF-8 sequence */
      int cp = decode_utf8(&p);
      encode_utf8(&b, cp);
    } else {
      luaL_addchar(b, *p);
      p++;
    }
  }
  
  if (*p != '"')
    return NULL;
  p++;
  
  luaL_pushresult(&b);
  return p;
}


/* Parse JSON number */
static const char *json_parse_number(lua_State *L, const char *p) {
  const char *start = p;
  
  /* Optional minus */
  if (*p == '-') p++;
  
  /* Integer part */
  if (*p >= '0' && *p <= '9') {
    if (*p == '0' && p[1] >= '0' && p[1] <= '9')
      return NULL;  /* Leading zero not allowed */
    while (*p >= '0' && *p <= '9') p++;
  } else {
    return NULL;
  }
  
  /* Fractional part */
  if (*p == '.') {
    p++;
    if (!(*p >= '0' && *p <= '9'))
      return NULL;
    while (*p >= '0' && *p <= '9') p++;
  }
  
  /* Exponent part */
  if (*p == 'e' || *p == 'E') {
    p++;
    if (*p == '+' || *p == '-') p++;
    if (!(*p >= '0' && *p <= '9'))
      return NULL;
    while (*p >= '0' && *p <= '9') p++;
  }
  
  /* Convert to number */
  size_t len = p - start;
  char *buf = (char *)malloc(len + 1);
  if (!buf) return NULL;
  memcpy(buf, start, len);
  buf[len] = '\0';
  
  /* Try integer first */
  char *endptr;
  lua_Integer ival = strtoll(buf, &endptr, 10);
  if (*endptr == '\0') {
    lua_pushinteger(L, ival);
    free(buf);
    return p;
  }
  
  /* Try number */
  double dval = strtod(buf, &endptr);
  if (*endptr == '\0') {
    lua_pushnumber(L, dval);
    free(buf);
    return p;
  }
  
  free(buf);
  return NULL;
}


/* Parse JSON object */
static const char *json_parse_object(lua_State *L, const char *p) {
  if (*p != '{')
    return NULL;
  p++;
  
  p = skip_whitespace(p);
  lua_createtable(L, 0, 4);
  
  if (*p == '}') {
    p++;
    return p;
  }
  
  while (1) {
    p = skip_whitespace(p);
    
    /* Key */
    const char *key_start = p;
    if (*p == '"') {
      p = json_parse_string(L, p);
      if (!p) return NULL;
    } else if (*p >= '0' && *p <= '9') {
      /* Number as key */
      p = json_parse_number(L, p);
      if (!p) return NULL;
      /* Convert number to string key */
      lua_tolstring(L, -1, NULL);  /* ensure it's a string */
    } else {
      return NULL;
    }
    
    p = skip_whitespace(p);
    if (*p != ':') return NULL;
    p++;
    
    /* Value */
    p = json_parse_value(L, p, NULL);
    if (!p) return NULL;
    
    /* Set table entry */
    lua_insert(L, -2);  /* move value below key */
    lua_settable(L, -3);
    
    p = skip_whitespace(p);
    if (*p == '}') {
      p++;
      return p;
    }
    if (*p != ',') return NULL;
    p++;
  }
}


/* Parse JSON array */
static const char *json_parse_array(lua_State *L, const char *p) {
  if (*p != '[')
    return NULL;
  p++;
  
  p = skip_whitespace(p);
  lua_createtable(L, 0, 4);
  
  if (*p == ']') {
    p++;
    return p;
  }
  
  int n = 0;
  while (1) {
    p = json_parse_value(L, p, NULL);
    if (!p) return NULL;
    
    n++;
    lua_pushinteger(L, n);
    lua_insert(L, -2);
    lua_settable(L, -3);
    
    p = skip_whitespace(p);
    if (*p == ']') {
      p++;
      return p;
    }
    if (*p != ',') return NULL;
    p++;
  }
}


/* Parse JSON value */
static const char *json_parse_value(lua_State *L, const char *p, int *has_error) {
  p = skip_whitespace(p);
  
  if (!*p) {
    if (has_error) *has_error = 1;
    return NULL;
  }
  
  switch (*p) {
    case 'n':
      if (strncmp(p, "null", 4) == 0) {
        lua_pushnil(L);
        return p + 4;
      }
      return NULL;
      
    case 't':
      if (strncmp(p, "true", 4) == 0) {
        lua_pushboolean(L, 1);
        return p + 4;
      }
      return NULL;
      
    case 'f':
      if (strncmp(p, "false", 5) == 0) {
        lua_pushboolean(L, 0);
        return p + 5;
      }
      return NULL;
      
    case '"':
      return json_parse_string(L, p);
      
    case '{':
      return json_parse_object(L, p);
      
    case '[':
      return json_parse_array(L, p);
      
    case '-':
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
      return json_parse_number(L, p);
      
    default:
      return NULL;
  }
}


/* json.decode(str) - decode JSON string to Lua value */
static int json_decode(lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  
  /* Skip UTF-8 BOM if present */
  if (has_utf8_bom(s)) {
    s += 3;
    len -= 3;
  }
  
  int has_error = 0;
  const char *p = json_parse_value(L, s, &has_error);
  
  if (!p || has_error)
    return luaL_error(L, "invalid JSON");
  
  /* Check for trailing content */
  p = skip_whitespace(p);
  if (*p)
    return luaL_error(L, "invalid JSON: trailing content");
  
  return 1;
}


/* json.decode_safe(str) - decode with error handling */
static int json_decode_safe(lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  
  /* Skip UTF-8 BOM if present */
  if (has_utf8_bom(s)) {
    s += 3;
    len -= 3;
  }
  
  int has_error = 0;
  const char *p = json_parse_value(L, s, &has_error);
  
  if (!p || has_error) {
    lua_pushnil(L);
    lua_pushstring(L, "invalid JSON");
    return 2;
  }
  
  /* Check for trailing content */
  p = skip_whitespace(p);
  if (*p) {
    lua_pushnil(L);
    lua_pushstring(L, "invalid JSON: trailing content");
    return 2;
  }
  
  lua_pushboolean(L, 1);
  return 2;
}


/* json.null - singleton null value */
static int json_null(lua_State *L) {
  JsonNull *n = (JsonNull *)lua_newuserdata(L, sizeof(JsonNull));
  n->dummy = 0;
  luaL_getmetatable(L, "json.null");
  lua_setmetatable(L, -2);
  return 1;
}


/* json.isnull(value) - check if value is json null */
static int json_isnull(lua_State *L) {
  if (lua_isuserdata(L, 1)) {
    luaL_getmetatable(L, "json.null");
    if (lua_getmetatable(L, 1) && lua_rawequal(L, -1, -2)) {
      lua_pushboolean(L, 1);
      return 1;
    }
  }
  lua_pushboolean(L, 0);
  return 1;
}


/* __eq metamethod for null */
static int null_eq(lua_State *L) {
  if (lua_isuserdata(L, 1) && lua_isuserdata(L, 2)) {
    luaL_getmetatable(L, "json.null");
    if (lua_getmetatable(L, 1) && lua_getmetatable(L, 2) &&
        lua_rawequal(L, -1, -2)) {
      lua_pushboolean(L, 1);
      return 1;
    }
  }
  lua_pushboolean(L, 0);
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


LUAMOD_API int luaopen_json(lua_State *L) {
  /* Create null metatable */
  luaL_newmetatable(L, "json.null");
  lua_pushcfunction(L, null_eq, "__eq");
  lua_setfield(L, -2, "__eq");
  lua_pop(L, 1);
  
  /* Create library table */
  luaL_newlib(L, json_funcs);
  
  /* Add null constant */
  json_null(L);
  lua_setfield(L, -2, "null");
  
  return 1;
}
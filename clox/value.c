#include "value.h"

#include <float.h>
#include <stdint.h>
#include <string.h>

#include "hash.h"
#include "object.h"
#include "strings.h"

const char *value_type_string(enum value_type type)
{
    switch (type) {
    case VALUE_NONE:
        return "NONE";
    case VALUE_NUMBER:
        return "number";
    case VALUE_BOOL:
        return "bool";
    case VALUE_NIL:
        return "nil";
    case VALUE_STRING:
        return "string";
    case VALUE_FUNCTION:
    case VALUE_CLOSURE:
    case VALUE_NATIVE_FUNCTION:
        return "function";
    }
}

const value none_value = (value){ ._type = _VALUE_NONE };

value number_value(double number)
{
    return (value){ ._type = _VALUE_NUMBER, ._number = number };
}

value bool_value(bool bool_)
{
    return (value){ ._type = _VALUE_BOOL, ._bool = bool_ };
}

const value nil_value = (value){ ._type = _VALUE_NIL };

value object_value(struct object *object)
{
    return (value){ ._type = _VALUE_OBJECT, ._object = object };
}

bool value_is_object(value value)
{
    return value._type == _VALUE_OBJECT;
}

double value_as_number(value value)
{
    return value._number;
}

bool value_as_bool(value value)
{
    return value._bool;
}

struct object *value_as_object(value value)
{
    return value._object;
}

enum value_type value_type(value value)
{
    if (value._type == _VALUE_OBJECT)
        return object_value_type(value_as_object(value));
    // All _value_type members apart from _VALUE_OBJECT are equal their equivalent value_type
    return (enum value_type)value._type;
}

bool values_are_equal(value a, value b)
{
    if (a._type != b._type)
        return false;
    switch (a._type) {
    case _VALUE_NUMBER:
        return a._number == b._number;
    case _VALUE_BOOL:
        return a._bool == b._bool;
    case _VALUE_NONE:
    case _VALUE_NIL:
        return true;
    case _VALUE_OBJECT:
        return a._object == b._object;
    }
}

bool value_is_truthy(value value)
{
    switch (value_type(value)) {
    case VALUE_BOOL:
        return value_as_bool(value);
    case VALUE_NIL:
        return false;
    default:
        return true;
    }
}

char *value_string(value value)
{
    switch (value_type(value)) {
    case VALUE_NONE:
        return xstrdup("NONE");
    case VALUE_NUMBER: {
        char *out;
        xasprintf(&out, "%.*g", DBL_DECIMAL_DIG, value_as_number(value));
        return out;
    }
    case VALUE_BOOL:
        return xstrdup(value_as_bool(value) ? "true" : "false");
    case VALUE_NIL:
        return xstrdup("nil");
    case VALUE_STRING:
    case VALUE_FUNCTION:
    case VALUE_CLOSURE:
    case VALUE_NATIVE_FUNCTION:
        return object_string(NULL, value._object);
    }
}

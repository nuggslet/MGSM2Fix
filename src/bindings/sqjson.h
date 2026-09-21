#pragma once

#include "squirrel.h"
#include "ketchup_assets.h"

static_assert(sizeof(SQInteger) == 4 && sizeof(SQFloat) == 4);

template <Squirk Q>
void SQPushJson(HSQUIRRELVM<Q> v, const nlohmann::json &value)
{
    switch (value.type())
    {
    case nlohmann::json::value_t::null: sq_pushnull(v); break;
    case nlohmann::json::value_t::boolean: sq_pushbool(v, value.get<bool>()); break;
    case nlohmann::json::value_t::number_integer: sq_pushinteger(v, value.get<SQInteger>()); break;
    case nlohmann::json::value_t::number_unsigned: sq_pushinteger(v, value.get<SQInteger>()); break;
    case nlohmann::json::value_t::number_float: sq_pushfloat(v, value.get<SQFloat>()); break;
    case nlohmann::json::value_t::string:
    {
        const auto &text = value.get_ref<const std::string &>();
        sq_pushstring(v, text.data(), static_cast<SQInteger>(text.size()));
        break;
    }

    case nlohmann::json::value_t::object:
        sq_newtable(v);
        for (const auto &[key, child] : value.items())
        {
            sq_pushstring(v, key.data(), static_cast<SQInteger>(key.size()));
            SQPushJson(v, child);
            if (SQ_FAILED(sq_newslot(v, -3, SQFalse)))
                throw std::runtime_error("Cannot create asset JSON table slot");
        }
        break;
    case nlohmann::json::value_t::array:
        sq_newarray(v, 0);
        for (const auto &child : value)
        {
            SQPushJson(v, child);
            if (SQ_FAILED(sq_arrayappend(v, -2)))
                throw std::runtime_error("Cannot append asset JSON array element");
        }
        break;
    default: throw std::invalid_argument("Unsupported asset JSON value");
    }
}

template <Squirk Q, class LogError>
SQInteger SQFindJson(HSQUIRRELVM<Q> v, SQFUNCTION<Q> original,
    const nlohmann::json &root, const std::string &name, LogError logError)
{
    const auto top = sq_gettop(v);
    try
    {
        const auto result = original(v);
        if (result < 0 || (result == 1 && sq_gettype(v, -1) == OT_NULL)) return result;
        if (result != 1) throw std::runtime_error("Unexpected Resource.find return count");
        sq_pushstring(v, "root", -1);
        if (SQ_FAILED(sq_get(v, -2)))
            throw std::invalid_argument("JSON replacement requires a decoded PSB resource; use raw for binary loads");
        sq_settop(v, top);
        sq_newtable(v);
        sq_pushstring(v, "root", -1);
        SQPushJson(v, root);
        if (SQ_FAILED(sq_newslot(v, -3, SQFalse)))
            throw std::runtime_error("Cannot publish asset JSON root");
        return 1;
    }
    catch (const std::exception &error)
    {
        sq_settop(v, top);
        const auto message = "Asset JSON " + name + ": " + error.what();
        logError(message);
        return sq_throwerror(v, message.c_str());
    }
}

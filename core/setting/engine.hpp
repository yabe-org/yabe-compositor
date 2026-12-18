#pragma once

#include <cassert>
#include <functional>
#include <lua.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#ifdef YABE_SETTING_ENABLE_META_FILE_GENERATION
#include "core/setting/reference.hpp"
#endif
#include "common/common.hpp"
#include "common/is-vector.hpp"
#include "core/setting/schema/dispatcher-id.hpp"
#include "core/setting/schema/enumeration.hpp"
#include "core/setting/schema/lua-function.hpp"
#include "core/setting/schema/table.hpp"

namespace yabe::core::setting {
namespace schema {
class FunctionEntryBase;
}  // namespace schema

// to avoid header name collision (lua.hpp), it is named Engine
// but actually it is only for Lua
class Engine {
 public:
  DISABLE_MOVE_AND_COPY(Engine);
  explicit Engine();
  ~Engine();

  void initialize(const std::function<void(Engine*)>& initializer);
  void do_string(const char* config_contents);
  void add_error_message(std::string&& message);

  /// errors in the function are logged with traceback
  template <typename... Args>
  void call_function(int function_ref, const Args&... args) {
    const int message_handler_index = this->push_function(function_ref);
    (this->push_stack_value(args), ...);
    this->call_pushed_function(sizeof...(Args), message_handler_index);
  }
  void unref_function(int function_ref);

  void create_table(const char*           name,
      const std::function<void(Engine*)>& handle_initialize_table);

  void create_field(const char* name, int value);
  void create_field(
      const char* name, std::unique_ptr<schema::FunctionEntryBase>&& handler);

  void push_stack_value(int value);
  void push_stack_value(schema::DispatcherId value);

  template <typename T>
  std::optional<T> get_stack_value(int stack_index) {
    std::function<int(lua_State*, int)>     checker;
    std::function<T(lua_State*, int, int*)> getter;
    // this vector branch does not use checker / getter,
    // but this check should be here to avoid compilation error
    if constexpr (common::IsVector<T>::value) {
      if (!lua_istable(this->l_, stack_index)) {
        return std::nullopt;
      }
      using ValueType = typename common::IsVector<T>::value_type;
      // using T disables syntax highlight and completion
      std::vector<ValueType> result;
      auto                   len = luaL_len(this->l_, stack_index);
      for (lua_Integer i = 1; i <= len; ++i) {
        lua_geti(this->l_, stack_index, i);
        auto value = this->get_stack_value<ValueType>(-1);
        lua_pop(this->l_, 1);
        if (!value) {
          return std::nullopt;
        }
        result.push_back(*value);
      }
      return result;
    } else if constexpr (std::is_same_v<T, bool>) {
      checker = [](lua_State* l, int index) {
        // this is macro so cannot be passed directly
        return lua_isboolean(l, index);
      };
      getter = [](lua_State* l, int index, const int* /*len*/) {
        return lua_toboolean(l, index) != 0;
      };
    } else if constexpr (std::is_same_v<T, int>) {
      checker = lua_isinteger;
      getter  = lua_tointegerx;
    } else if constexpr (std::is_same_v<T, double>) {
      checker = lua_isnumber;
      getter  = lua_tonumberx;
    } else if constexpr (std::is_same_v<T, schema::DispatcherId>) {
      checker = lua_isinteger;
      getter  = [](lua_State* l, int index, const int* /*len*/) -> T {
        return static_cast<int>(lua_tointeger(l, index));
      };
    } else if constexpr (std::is_same_v<T, std::string>) {
      checker = lua_isstring;
      getter  = [](lua_State* l, int index, const int* /*len*/) {
        const auto* const str = lua_tostring(l, index);
        return str ? std::string(str) : std::string();
      };
    } else if constexpr (schema::IsLuaFunction<T>::value) {
      checker = [](lua_State* l, int index) {
        // this is macro so cannot be passed directly
        return static_cast<int>(lua_isfunction(l, index));
      };
      getter = [](lua_State* l, int index, const int* /*len*/) {
        lua_pushvalue(l, index);
        return T{.ref = luaL_ref(l, LUA_REGISTRYINDEX)};
      };
    } else {
      static_assert(false, "Unsupported type for get_field");
    }

    std::optional<T> result = std::nullopt;
    if (checker(this->l_, stack_index)) {
      result = getter(this->l_, stack_index, nullptr);
    }
    return result;
  }

  template <typename T>
  std::optional<T> get_table_field(int table_index, const char* field_name) {
    if (!lua_istable(this->l_, table_index)) {
      return std::nullopt;
    }
    lua_getfield(this->l_, table_index, field_name);
    auto result = this->get_stack_value<T>(-1);
    lua_pop(this->l_, 1);
    return result;
  }

  template <typename... Fields>
  std::optional<schema::TableValue<schema::Table<Fields...>>> get_stack_value(
      int stack_index, const schema::Table<Fields...>& schema) {
    if (!lua_istable(this->l_, stack_index)) {
      return std::nullopt;
    }
    stack_index = lua_absindex(this->l_, stack_index);

    schema::TableValue<schema::Table<Fields...>> result{schema};
    bool                                         is_valid = true;
    std::apply(
        [this, stack_index, &result, &is_valid](const auto&... fields) {
          auto read_field = [this, stack_index, &result, &is_valid](
                                const auto& field) {
            using Field = std::remove_cvref_t<decltype(field)>;
            lua_getfield(this->l_, stack_index, Field::kName.value.data());
            if (lua_isnil(this->l_, -1)) {
              lua_pop(this->l_, 1);
              return;
            }

            if constexpr (requires { field.type; }) {
              auto value = this->get_stack_value(-1, field.type);
              if (value) {
                result.template set<Field::kName>(std::move(*value));
              } else {
                is_valid = false;
              }
            } else if constexpr (schema::SettingEnum<
                                     typename Field::ValueType>) {
              using ValueType = typename Field::ValueType;
              // unlike other types, an unknown value falls back to default
              // (the field is not set) instead of making the table invalid
              if (lua_type(this->l_, -1) != LUA_TSTRING) {
                is_valid = false;
              } else {
                const std::string_view name = lua_tostring(this->l_, -1);
                if (auto value = schema::parse_enum<ValueType>(name)) {
                  result.template set<Field::kName>(*value);
                } else {
                  LOG_ERR("'{}' is invalid ({}); expected: {}",
                      static_cast<std::string_view>(Field::kName), name,
                      schema::joined_enum_names<ValueType>());
                }
              }
            } else {
              auto value = this->get_stack_value<typename Field::ValueType>(-1);
              if (value) {
                result.template set<Field::kName>(std::move(*value));
              } else {
                is_valid = false;
              }
            }
            lua_pop(this->l_, 1);
          };
          (read_field(fields), ...);
        },
        schema.fields);
    if (!is_valid) {
      return std::nullopt;
    }
    return result;
  }

 private:
  /// @brief pushes the message handler and the function
  /// @return stack index of the message handler
  int  push_function(int function_ref);
  void call_pushed_function(int num_args, int message_handler_index);

  void push_reference_namespace(const char* name);
  void pop_reference_namespace();
  void add_reference_constant(const char* name);
  void add_reference_function(
      const char* name, const schema::FunctionEntryBase& handler);

  lua_State*                                              l_;
  std::vector<std::unique_ptr<schema::FunctionEntryBase>> handlers_;
  std::vector<std::string>                                error_messages_;

#ifdef YABE_SETTING_ENABLE_META_FILE_GENERATION
 public:
  [[nodiscard]] const reference::Reference& reference() const {
    return this->reference_;
  }

 private:
  struct ReferenceNamespaceFrame {
    std::size_t index;
    /// prefix of unique names of namespaces and tables defined in it
    std::string name_prefix;
  };
  reference::Reference                 reference_;
  std::vector<ReferenceNamespaceFrame> reference_namespace_stack_;
#endif
};
}  // namespace yabe::core::setting

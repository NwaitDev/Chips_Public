#pragma once

#include <string>
#include <unordered_set>

namespace cpp_names
{
    inline std::string escaped(const std::string &name)
    {
        std::string out;
        out.reserve(name.size());
        for (char c : name)
        {
            out += c;
            if (c == '_')
                out += '_';
        }
        return out;
    }

    inline bool isReserved(const std::string &name)
    {
        static const std::unordered_set<std::string> reserved = {
            "alignas", "alignof", "and", "and_eq", "asm", "atomic_cancel", "atomic_commit",
            "atomic_noexcept", "auto", "bitand", "bitor", "bool", "break", "case", "catch", "char",
            "char8_t", "char16_t", "char32_t", "class", "compl", "concept", "const", "consteval",
            "constexpr", "constinit", "const_cast", "continue", "co_await", "co_return", "co_yield",
            "decltype", "default", "delete", "do", "double", "dynamic_cast", "else", "enum",
            "explicit", "export", "extern", "false", "final", "float", "for", "friend", "goto", "if",
            "import", "inline", "int", "long", "module", "mutable", "namespace", "new", "noexcept",
            "not", "not_eq", "nullptr", "operator", "or", "or_eq", "override", "private", "protected",
            "public", "reflexpr", "register", "reinterpret_cast", "requires", "return", "short",
            "signed", "sizeof", "static", "static_assert", "static_cast", "struct", "switch",
            "synchronized", "template", "this", "thread_local", "throw", "true", "try", "typedef",
            "typeid", "typename", "union", "unsigned", "using", "virtual", "void", "volatile",
            "wchar_t", "while", "xor", "xor_eq", "NULL", "assert", "errno",
            "chips", "std", "range", "ones", "zeros", "min", "max", "imin", "imax", "fmin", "fmax",
            "abs", "pow", "sqrt", "isqrt", "fsqrt", "sin", "cos", "tan", "asin", "acos", "atan",
            "exp", "log", "random", "randin01", "input"};
        return reserved.count(name) != 0;
    }

    inline std::string cppName(const std::string &name)
    {
        const std::string e = escaped(name);
        return isReserved(e) ? e + "_" : e;
    }
}

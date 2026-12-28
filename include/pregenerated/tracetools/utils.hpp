// Stub tracetools/utils.hpp – ROC build (TRACETOOLS_DISABLED)
#ifndef TRACETOOLS__UTILS_HPP_
#define TRACETOOLS__UTILS_HPP_

#include "tracetools/config.h"

// When TRACETOOLS_DISABLED the namespace block below is compiled out.
#ifndef TRACETOOLS_DISABLED

namespace tracetools {
namespace detail {
char * demangle_symbol(const char * mangled);
char * get_symbol_funcptr(const void * funcptr);
}  // namespace detail

template<typename T, typename ... U>
char * get_symbol(std::function<T(U...)> f)
{
  typedef T (fnType)(U...);
  fnType ** fnPointer = f.template target<fnType *>();
  if (fnPointer != nullptr) {
    void * funcptr = reinterpret_cast<void *>(*fnPointer);
    return detail::get_symbol_funcptr(funcptr);
  }
  return detail::demangle_symbol(f.target_type().name());
}

template<typename L>
char * get_symbol(L && l)
{
  return detail::demangle_symbol(typeid(l).name());
}

}  // namespace tracetools

#endif  // TRACETOOLS_DISABLED

#endif  // TRACETOOLS__UTILS_HPP_

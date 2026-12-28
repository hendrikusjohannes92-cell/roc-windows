// Stub tracetools/visibility_control.hpp
#ifndef TRACETOOLS__VISIBILITY_CONTROL_HPP_
#define TRACETOOLS__VISIBILITY_CONTROL_HPP_

#if defined _WIN32 || defined __CYGWIN__
  #define TRACETOOLS_EXPORT __declspec(dllexport)
  #define TRACETOOLS_IMPORT __declspec(dllimport)
  #define TRACETOOLS_PUBLIC_TYPE TRACETOOLS_IMPORT
#else
  #define TRACETOOLS_EXPORT __attribute__((visibility("default")))
  #define TRACETOOLS_IMPORT
  #define TRACETOOLS_PUBLIC_TYPE
#endif

#ifdef TRACETOOLS_BUILDING_DLL
  #define TRACETOOLS_PUBLIC TRACETOOLS_EXPORT
#else
  #define TRACETOOLS_PUBLIC TRACETOOLS_IMPORT
#endif
#define TRACETOOLS_LOCAL

#endif  // TRACETOOLS__VISIBILITY_CONTROL_HPP_

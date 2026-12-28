// generated from rosidl_generator_c/resource/idl__struct.h.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

// IWYU pragma: private, include "roc_interfaces/msg/osc.h"


#ifndef ROC_INTERFACES__MSG__DETAIL__OSC__STRUCT_H_
#define ROC_INTERFACES__MSG__DETAIL__OSC__STRUCT_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Constants defined in the message

// Include directives for member types
// Member 'address'
// Member 'types'
// Member 'strings'
#include "rosidl_runtime_c/string.h"
// Member 'numbers'
#include "rosidl_runtime_c/primitives_sequence.h"

/// Struct defined in msg/Osc in the package roc_interfaces.
/**
  * One Open Sound Control message, for messages that fit no other type.
  *
  * "roc osc" publishes this when an OSC message mixes numbers and texts, and
  * turns it back into the same OSC message on the way out.
  *
  * types has one letter per argument, in order:
  *   i   a whole number, the next entry of numbers
  *   f   a number, the next entry of numbers
  *   s   a text, the next entry of strings
 */
typedef struct roc_interfaces__msg__Osc
{
  /// the OSC address; empty means the name of the topic
  rosidl_runtime_c__String address;
  rosidl_runtime_c__String types;
  rosidl_runtime_c__double__Sequence numbers;
  rosidl_runtime_c__String__Sequence strings;
} roc_interfaces__msg__Osc;

// Struct for a sequence of roc_interfaces__msg__Osc.
typedef struct roc_interfaces__msg__Osc__Sequence
{
  roc_interfaces__msg__Osc * data;
  /// The number of valid items in data
  size_t size;
  /// The number of allocated items in data
  size_t capacity;
} roc_interfaces__msg__Osc__Sequence;

#ifdef __cplusplus
}
#endif

#endif  // ROC_INTERFACES__MSG__DETAIL__OSC__STRUCT_H_

// generated from rosidl_generator_c/resource/idl__functions.c.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice
#include "roc_interfaces/msg/detail/osc__functions.h"

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "rcutils/allocator.h"


// Include directives for member types
// Member `address`
// Member `types`
// Member `strings`
#include "rosidl_runtime_c/string_functions.h"
// Member `numbers`
#include "rosidl_runtime_c/primitives_sequence_functions.h"

bool
roc_interfaces__msg__Osc__init(roc_interfaces__msg__Osc * msg)
{
  if (!msg) {
    return false;
  }
  // address
  if (!rosidl_runtime_c__String__init(&msg->address)) {
    roc_interfaces__msg__Osc__fini(msg);
    return false;
  }
  // types
  if (!rosidl_runtime_c__String__init(&msg->types)) {
    roc_interfaces__msg__Osc__fini(msg);
    return false;
  }
  // numbers
  if (!rosidl_runtime_c__double__Sequence__init(&msg->numbers, 0)) {
    roc_interfaces__msg__Osc__fini(msg);
    return false;
  }
  // strings
  if (!rosidl_runtime_c__String__Sequence__init(&msg->strings, 0)) {
    roc_interfaces__msg__Osc__fini(msg);
    return false;
  }
  return true;
}

void
roc_interfaces__msg__Osc__fini(roc_interfaces__msg__Osc * msg)
{
  if (!msg) {
    return;
  }
  // address
  rosidl_runtime_c__String__fini(&msg->address);
  // types
  rosidl_runtime_c__String__fini(&msg->types);
  // numbers
  rosidl_runtime_c__double__Sequence__fini(&msg->numbers);
  // strings
  rosidl_runtime_c__String__Sequence__fini(&msg->strings);
}

bool
roc_interfaces__msg__Osc__are_equal(const roc_interfaces__msg__Osc * lhs, const roc_interfaces__msg__Osc * rhs)
{
  if (!lhs || !rhs) {
    return false;
  }
  // address
  if (!rosidl_runtime_c__String__are_equal(
      &(lhs->address), &(rhs->address)))
  {
    return false;
  }
  // types
  if (!rosidl_runtime_c__String__are_equal(
      &(lhs->types), &(rhs->types)))
  {
    return false;
  }
  // numbers
  if (!rosidl_runtime_c__double__Sequence__are_equal(
      &(lhs->numbers), &(rhs->numbers)))
  {
    return false;
  }
  // strings
  if (!rosidl_runtime_c__String__Sequence__are_equal(
      &(lhs->strings), &(rhs->strings)))
  {
    return false;
  }
  return true;
}

bool
roc_interfaces__msg__Osc__copy(
  const roc_interfaces__msg__Osc * input,
  roc_interfaces__msg__Osc * output)
{
  if (!input || !output) {
    return false;
  }
  // address
  if (!rosidl_runtime_c__String__copy(
      &(input->address), &(output->address)))
  {
    return false;
  }
  // types
  if (!rosidl_runtime_c__String__copy(
      &(input->types), &(output->types)))
  {
    return false;
  }
  // numbers
  if (!rosidl_runtime_c__double__Sequence__copy(
      &(input->numbers), &(output->numbers)))
  {
    return false;
  }
  // strings
  if (!rosidl_runtime_c__String__Sequence__copy(
      &(input->strings), &(output->strings)))
  {
    return false;
  }
  return true;
}

roc_interfaces__msg__Osc *
roc_interfaces__msg__Osc__create(void)
{
  rcutils_allocator_t allocator = rcutils_get_default_allocator();
  roc_interfaces__msg__Osc * msg = (roc_interfaces__msg__Osc *)allocator.allocate(sizeof(roc_interfaces__msg__Osc), allocator.state);
  if (!msg) {
    return NULL;
  }
  memset(msg, 0, sizeof(roc_interfaces__msg__Osc));
  bool success = roc_interfaces__msg__Osc__init(msg);
  if (!success) {
    allocator.deallocate(msg, allocator.state);
    return NULL;
  }
  return msg;
}

void
roc_interfaces__msg__Osc__destroy(roc_interfaces__msg__Osc * msg)
{
  rcutils_allocator_t allocator = rcutils_get_default_allocator();
  if (msg) {
    roc_interfaces__msg__Osc__fini(msg);
  }
  allocator.deallocate(msg, allocator.state);
}


bool
roc_interfaces__msg__Osc__Sequence__init(roc_interfaces__msg__Osc__Sequence * array, size_t size)
{
  if (!array) {
    return false;
  }
  rcutils_allocator_t allocator = rcutils_get_default_allocator();
  roc_interfaces__msg__Osc * data = NULL;

  if (size) {
    if (size > SIZE_MAX / sizeof(roc_interfaces__msg__Osc)) {
      return false;
    }
    data = (roc_interfaces__msg__Osc *)allocator.zero_allocate(size, sizeof(roc_interfaces__msg__Osc), allocator.state);
    if (!data) {
      return false;
    }
    // initialize all array elements
    size_t i;
    for (i = 0; i < size; ++i) {
      bool success = roc_interfaces__msg__Osc__init(&data[i]);
      if (!success) {
        break;
      }
    }
    if (i < size) {
      // if initialization failed finalize the already initialized array elements
      for (; i > 0; --i) {
        roc_interfaces__msg__Osc__fini(&data[i - 1]);
      }
      allocator.deallocate(data, allocator.state);
      return false;
    }
  }
  array->data = data;
  array->size = size;
  array->capacity = size;
  return true;
}

void
roc_interfaces__msg__Osc__Sequence__fini(roc_interfaces__msg__Osc__Sequence * array)
{
  if (!array) {
    return;
  }
  rcutils_allocator_t allocator = rcutils_get_default_allocator();

  if (array->data) {
    // ensure that data and capacity values are consistent
    assert(array->capacity > 0);
    // finalize all array elements
    for (size_t i = 0; i < array->capacity; ++i) {
      roc_interfaces__msg__Osc__fini(&array->data[i]);
    }
    allocator.deallocate(array->data, allocator.state);
    array->data = NULL;
    array->size = 0;
    array->capacity = 0;
  } else {
    // ensure that data, size, and capacity values are consistent
    assert(0 == array->size);
    assert(0 == array->capacity);
  }
}

roc_interfaces__msg__Osc__Sequence *
roc_interfaces__msg__Osc__Sequence__create(size_t size)
{
  rcutils_allocator_t allocator = rcutils_get_default_allocator();
  roc_interfaces__msg__Osc__Sequence * array = (roc_interfaces__msg__Osc__Sequence *)allocator.allocate(sizeof(roc_interfaces__msg__Osc__Sequence), allocator.state);
  if (!array) {
    return NULL;
  }
  bool success = roc_interfaces__msg__Osc__Sequence__init(array, size);
  if (!success) {
    allocator.deallocate(array, allocator.state);
    return NULL;
  }
  return array;
}

void
roc_interfaces__msg__Osc__Sequence__destroy(roc_interfaces__msg__Osc__Sequence * array)
{
  rcutils_allocator_t allocator = rcutils_get_default_allocator();
  if (array) {
    roc_interfaces__msg__Osc__Sequence__fini(array);
  }
  allocator.deallocate(array, allocator.state);
}

bool
roc_interfaces__msg__Osc__Sequence__are_equal(const roc_interfaces__msg__Osc__Sequence * lhs, const roc_interfaces__msg__Osc__Sequence * rhs)
{
  if (!lhs || !rhs) {
    return false;
  }
  if (lhs->size != rhs->size) {
    return false;
  }
  for (size_t i = 0; i < lhs->size; ++i) {
    if (!roc_interfaces__msg__Osc__are_equal(&(lhs->data[i]), &(rhs->data[i]))) {
      return false;
    }
  }
  return true;
}

bool
roc_interfaces__msg__Osc__Sequence__copy(
  const roc_interfaces__msg__Osc__Sequence * input,
  roc_interfaces__msg__Osc__Sequence * output)
{
  if (!input || !output) {
    return false;
  }
  if (output->capacity < input->size) {
    if (input->size > SIZE_MAX / sizeof(roc_interfaces__msg__Osc)) {
      return false;
    }
    const size_t allocation_size =
      input->size * sizeof(roc_interfaces__msg__Osc);
    rcutils_allocator_t allocator = rcutils_get_default_allocator();
    roc_interfaces__msg__Osc * data =
      (roc_interfaces__msg__Osc *)allocator.reallocate(
      output->data, allocation_size, allocator.state);
    if (!data) {
      return false;
    }
    // If reallocation succeeded, memory may or may not have been moved
    // to fulfill the allocation request, invalidating output->data.
    output->data = data;
    for (size_t i = output->capacity; i < input->size; ++i) {
      if (!roc_interfaces__msg__Osc__init(&output->data[i])) {
        // If initialization of any new item fails, roll back
        // all previously initialized items. Existing items
        // in output are to be left unmodified.
        for (; i-- > output->capacity; ) {
          roc_interfaces__msg__Osc__fini(&output->data[i]);
        }
        return false;
      }
    }
    output->capacity = input->size;
  }
  output->size = input->size;
  for (size_t i = 0; i < input->size; ++i) {
    if (!roc_interfaces__msg__Osc__copy(
        &(input->data[i]), &(output->data[i])))
    {
      return false;
    }
  }
  return true;
}

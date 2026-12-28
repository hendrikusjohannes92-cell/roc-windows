// generated from rosidl_generator_c/resource/idl__description.c.em
// with input from example_interfaces:msg/WString.idl
// generated code does not contain a copyright notice

#include "example_interfaces/msg/detail/w_string__functions.h"

ROSIDL_GENERATOR_C_PUBLIC_example_interfaces
const rosidl_type_hash_t *
example_interfaces__msg__WString__get_type_hash(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static rosidl_type_hash_t hash = {1, {
      0x32, 0x03, 0x3e, 0x06, 0xd9, 0xdf, 0xe5, 0x46,
      0x8c, 0x5d, 0x6e, 0x1d, 0xc8, 0xb7, 0xa2, 0x3c,
      0x89, 0x10, 0xba, 0xd0, 0x71, 0xcf, 0xd4, 0xe1,
      0x51, 0xa9, 0x51, 0xd5, 0x80, 0xe6, 0x8d, 0xd8,
    }};
  return &hash;
}

#include <assert.h>
#include <string.h>

// Include directives for referenced types

// Hashes for external referenced types
#ifndef NDEBUG
#endif

static char example_interfaces__msg__WString__TYPE_NAME[] = "example_interfaces/msg/WString";

// Define type names, field names, and default values
static char example_interfaces__msg__WString__FIELD_NAME__data[] = "data";

static rosidl_runtime_c__type_description__Field example_interfaces__msg__WString__FIELDS[] = {
  {
    {example_interfaces__msg__WString__FIELD_NAME__data, 4, 4},
    {
      rosidl_runtime_c__type_description__FieldType__FIELD_TYPE_WSTRING,
      0,
      0,
      {NULL, 0, 0},
    },
    {NULL, 0, 0},
  },
};

const rosidl_runtime_c__type_description__TypeDescription *
example_interfaces__msg__WString__get_type_description(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static bool constructed = false;
  static const rosidl_runtime_c__type_description__TypeDescription description = {
    {
      {example_interfaces__msg__WString__TYPE_NAME, 30, 30},
      {example_interfaces__msg__WString__FIELDS, 1, 1},
    },
    {NULL, 0, 0},
  };
  if (!constructed) {
    constructed = true;
  }
  return &description;
}

static char toplevel_type_raw_source[] =
  "// generated from rosidl_adapter/resource/msg.idl.em\n"
  "// with input from example_interfaces/msg/WString.msg\n"
  "// generated code does not contain a copyright notice\n"
  "\n"
  "\n"
  "module example_interfaces {\n"
  "  module msg {\n"
  "    @verbatim (language=\"comment\", text=\n"
  "      \"This is an example message of using a primitive datatype, wstring.\" \"\\\\n\"\n"
  "      \"If you want to test with this that\\'s fine, but if you are deploying\" \"\\\\n\"\n"
  "      \"it into a system you should create a semantically meaningful message type.\" \"\\\\n\"\n"
  "      \"If you want to embed it in another message, use the primitive data type instead.\")\n"
  "    struct WString {\n"
  "      wstring data;\n"
  "    };\n"
  "  };\n"
  "};";

static char idl_encoding[] = "idl";

// Define all individual source functions

const rosidl_runtime_c__type_description__TypeSource *
example_interfaces__msg__WString__get_individual_type_description_source(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static const rosidl_runtime_c__type_description__TypeSource source = {
    {example_interfaces__msg__WString__TYPE_NAME, 30, 30},
    {idl_encoding, 3, 3},
    {toplevel_type_raw_source, 642, 642},
  };
  return &source;
}

const rosidl_runtime_c__type_description__TypeSource__Sequence *
example_interfaces__msg__WString__get_type_description_sources(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static rosidl_runtime_c__type_description__TypeSource sources[1];
  static const rosidl_runtime_c__type_description__TypeSource__Sequence source_sequence = {sources, 1, 1};
  static bool constructed = false;
  if (!constructed) {
    sources[0] = *example_interfaces__msg__WString__get_individual_type_description_source(NULL),
    constructed = true;
  }
  return &source_sequence;
}

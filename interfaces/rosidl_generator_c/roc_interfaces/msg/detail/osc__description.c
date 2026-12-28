// generated from rosidl_generator_c/resource/idl__description.c.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

#include "roc_interfaces/msg/detail/osc__functions.h"

ROSIDL_GENERATOR_C_PUBLIC_roc_interfaces
const rosidl_type_hash_t *
roc_interfaces__msg__Osc__get_type_hash(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static rosidl_type_hash_t hash = {1, {
      0xe4, 0xd3, 0x99, 0x71, 0xbe, 0x31, 0x37, 0xfc,
      0x67, 0x99, 0x39, 0xf0, 0x8d, 0x51, 0xad, 0xd6,
      0xfe, 0x9a, 0xd1, 0x9b, 0x93, 0x2a, 0x17, 0xcc,
      0xcd, 0x4e, 0x91, 0xc6, 0x79, 0x82, 0x63, 0x0a,
    }};
  return &hash;
}

#include <assert.h>
#include <string.h>

// Include directives for referenced types

// Hashes for external referenced types
#ifndef NDEBUG
#endif

static char roc_interfaces__msg__Osc__TYPE_NAME[] = "roc_interfaces/msg/Osc";

// Define type names, field names, and default values
static char roc_interfaces__msg__Osc__FIELD_NAME__address[] = "address";
static char roc_interfaces__msg__Osc__FIELD_NAME__types[] = "types";
static char roc_interfaces__msg__Osc__FIELD_NAME__numbers[] = "numbers";
static char roc_interfaces__msg__Osc__FIELD_NAME__strings[] = "strings";

static rosidl_runtime_c__type_description__Field roc_interfaces__msg__Osc__FIELDS[] = {
  {
    {roc_interfaces__msg__Osc__FIELD_NAME__address, 7, 7},
    {
      rosidl_runtime_c__type_description__FieldType__FIELD_TYPE_STRING,
      0,
      0,
      {NULL, 0, 0},
    },
    {NULL, 0, 0},
  },
  {
    {roc_interfaces__msg__Osc__FIELD_NAME__types, 5, 5},
    {
      rosidl_runtime_c__type_description__FieldType__FIELD_TYPE_STRING,
      0,
      0,
      {NULL, 0, 0},
    },
    {NULL, 0, 0},
  },
  {
    {roc_interfaces__msg__Osc__FIELD_NAME__numbers, 7, 7},
    {
      rosidl_runtime_c__type_description__FieldType__FIELD_TYPE_DOUBLE_UNBOUNDED_SEQUENCE,
      0,
      0,
      {NULL, 0, 0},
    },
    {NULL, 0, 0},
  },
  {
    {roc_interfaces__msg__Osc__FIELD_NAME__strings, 7, 7},
    {
      rosidl_runtime_c__type_description__FieldType__FIELD_TYPE_STRING_UNBOUNDED_SEQUENCE,
      0,
      0,
      {NULL, 0, 0},
    },
    {NULL, 0, 0},
  },
};

const rosidl_runtime_c__type_description__TypeDescription *
roc_interfaces__msg__Osc__get_type_description(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static bool constructed = false;
  static const rosidl_runtime_c__type_description__TypeDescription description = {
    {
      {roc_interfaces__msg__Osc__TYPE_NAME, 22, 22},
      {roc_interfaces__msg__Osc__FIELDS, 4, 4},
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
  "// with input from roc_interfaces/msg/Osc.msg\n"
  "// generated code does not contain a copyright notice\n"
  "\n"
  "\n"
  "module roc_interfaces {\n"
  "  module msg {\n"
  "    @verbatim (language=\"comment\", text=\n"
  "      \"One Open Sound Control message, for messages that fit no other type.\" \"\\\\n\"\n"
  "      \"\" \"\\\\n\"\n"
  "      \"\\\\\"roc osc\\\\\" publishes this when an OSC message mixes numbers and texts, and\" \"\\\\n\"\n"
  "      \"turns it back into the same OSC message on the way out.\" \"\\\\n\"\n"
  "      \"\" \"\\\\n\"\n"
  "      \"types has one letter per argument, in order:\" \"\\\\n\"\n"
  "      \"  i   a whole number, the next entry of numbers\" \"\\\\n\"\n"
  "      \"  f   a number, the next entry of numbers\" \"\\\\n\"\n"
  "      \"  s   a text, the next entry of strings\")\n"
  "    struct Osc {\n"
  "      @verbatim (language=\"comment\", text=\n"
  "        \"the OSC address; empty means the name of the topic\")\n"
  "      string address;\n"
  "\n"
  "      string types;\n"
  "\n"
  "      sequence<double> numbers;\n"
  "\n"
  "      sequence<string> strings;\n"
  "    };\n"
  "  };\n"
  "};";

static char idl_encoding[] = "idl";

// Define all individual source functions

const rosidl_runtime_c__type_description__TypeSource *
roc_interfaces__msg__Osc__get_individual_type_description_source(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static const rosidl_runtime_c__type_description__TypeSource source = {
    {roc_interfaces__msg__Osc__TYPE_NAME, 22, 22},
    {idl_encoding, 3, 3},
    {toplevel_type_raw_source, 972, 972},
  };
  return &source;
}

const rosidl_runtime_c__type_description__TypeSource__Sequence *
roc_interfaces__msg__Osc__get_type_description_sources(
  const rosidl_message_type_support_t * type_support)
{
  (void)type_support;
  static rosidl_runtime_c__type_description__TypeSource sources[1];
  static const rosidl_runtime_c__type_description__TypeSource__Sequence source_sequence = {sources, 1, 1};
  static bool constructed = false;
  if (!constructed) {
    sources[0] = *roc_interfaces__msg__Osc__get_individual_type_description_source(NULL),
    constructed = true;
  }
  return &source_sequence;
}

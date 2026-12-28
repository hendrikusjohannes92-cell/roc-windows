// generated from rosidl_generator_cpp/resource/idl__struct.hpp.em
// with input from roc_interfaces:msg/Osc.idl
// generated code does not contain a copyright notice

// IWYU pragma: private, include "roc_interfaces/msg/osc.hpp"


#ifndef ROC_INTERFACES__MSG__DETAIL__OSC__STRUCT_HPP_
#define ROC_INTERFACES__MSG__DETAIL__OSC__STRUCT_HPP_

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "rosidl_runtime_cpp/bounded_vector.hpp"
#include "rosidl_runtime_cpp/message_initialization.hpp"


#ifndef _WIN32
# define DEPRECATED__roc_interfaces__msg__Osc __attribute__((deprecated))
#else
# define DEPRECATED__roc_interfaces__msg__Osc __declspec(deprecated)
#endif

namespace roc_interfaces
{

namespace msg
{

// message struct
template<class ContainerAllocator>
struct Osc_
{
  using Type = Osc_<ContainerAllocator>;

  explicit Osc_(rosidl_runtime_cpp::MessageInitialization _init = rosidl_runtime_cpp::MessageInitialization::ALL)
  {
    if (rosidl_runtime_cpp::MessageInitialization::ALL == _init ||
      rosidl_runtime_cpp::MessageInitialization::ZERO == _init)
    {
      this->address = "";
      this->types = "";
    }
  }

  explicit Osc_(const ContainerAllocator & _alloc, rosidl_runtime_cpp::MessageInitialization _init = rosidl_runtime_cpp::MessageInitialization::ALL)
  : address(_alloc),
    types(_alloc)
  {
    if (rosidl_runtime_cpp::MessageInitialization::ALL == _init ||
      rosidl_runtime_cpp::MessageInitialization::ZERO == _init)
    {
      this->address = "";
      this->types = "";
    }
  }

  // field types and members
  using _address_type =
    std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>>;
  _address_type address;
  using _types_type =
    std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>>;
  _types_type types;
  using _numbers_type =
    std::vector<double, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<double>>;
  _numbers_type numbers;
  using _strings_type =
    std::vector<std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>>>>;
  _strings_type strings;

  // setters for named parameter idiom
  Type & set__address(
    const std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>> & _arg)
  {
    this->address = _arg;
    return *this;
  }
  Type & set__types(
    const std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>> & _arg)
  {
    this->types = _arg;
    return *this;
  }
  Type & set__numbers(
    const std::vector<double, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<double>> & _arg)
  {
    this->numbers = _arg;
    return *this;
  }
  Type & set__strings(
    const std::vector<std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<std::basic_string<char, std::char_traits<char>, typename std::allocator_traits<ContainerAllocator>::template rebind_alloc<char>>>> & _arg)
  {
    this->strings = _arg;
    return *this;
  }

  // constant declarations

  // pointer types
  using RawPtr =
    roc_interfaces::msg::Osc_<ContainerAllocator> *;
  using ConstRawPtr =
    const roc_interfaces::msg::Osc_<ContainerAllocator> *;
  using SharedPtr =
    std::shared_ptr<roc_interfaces::msg::Osc_<ContainerAllocator>>;
  using ConstSharedPtr =
    std::shared_ptr<roc_interfaces::msg::Osc_<ContainerAllocator> const>;

  template<typename Deleter = std::default_delete<
      roc_interfaces::msg::Osc_<ContainerAllocator>>>
  using UniquePtrWithDeleter =
    std::unique_ptr<roc_interfaces::msg::Osc_<ContainerAllocator>, Deleter>;

  using UniquePtr = UniquePtrWithDeleter<>;

  template<typename Deleter = std::default_delete<
      roc_interfaces::msg::Osc_<ContainerAllocator>>>
  using ConstUniquePtrWithDeleter =
    std::unique_ptr<roc_interfaces::msg::Osc_<ContainerAllocator> const, Deleter>;
  using ConstUniquePtr = ConstUniquePtrWithDeleter<>;

  using WeakPtr =
    std::weak_ptr<roc_interfaces::msg::Osc_<ContainerAllocator>>;
  using ConstWeakPtr =
    std::weak_ptr<roc_interfaces::msg::Osc_<ContainerAllocator> const>;

  // pointer types similar to ROS 1, use SharedPtr / ConstSharedPtr instead
  // NOTE: Can't use 'using' here because GNU C++ can't parse attributes properly
  typedef DEPRECATED__roc_interfaces__msg__Osc
    std::shared_ptr<roc_interfaces::msg::Osc_<ContainerAllocator>>
    Ptr;
  typedef DEPRECATED__roc_interfaces__msg__Osc
    std::shared_ptr<roc_interfaces::msg::Osc_<ContainerAllocator> const>
    ConstPtr;

  // comparison operators
  bool operator==(const Osc_ & other) const
  {
    if (this->address != other.address) {
      return false;
    }
    if (this->types != other.types) {
      return false;
    }
    if (this->numbers != other.numbers) {
      return false;
    }
    if (this->strings != other.strings) {
      return false;
    }
    return true;
  }
  bool operator!=(const Osc_ & other) const
  {
    return !this->operator==(other);
  }
};  // struct Osc_

// alias to use template instance with default allocator
using Osc =
  roc_interfaces::msg::Osc_<std::allocator<void>>;

// constant definitions

}  // namespace msg

}  // namespace roc_interfaces

#endif  // ROC_INTERFACES__MSG__DETAIL__OSC__STRUCT_HPP_

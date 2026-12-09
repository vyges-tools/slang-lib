// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Vyges
//
// The `ir` value types the SystemVerilog frontend computes with, for a build without Yosys.
//
// A net is a plain 32-bit id owned by the graph on the far side of the C API. Ids 0, 1 and 2 are
// the constants 0, 1 and x; every other id is a graph net. A value is a vector of nets, least
// significant first. Nothing here touches a graph: the frontend builds values out of nets the
// backend hands back, and constants.
#ifndef VYGES_SLANG_ELAB_IR_H
#define VYGES_SLANG_ELAB_IR_H

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <vector>

// The frontend's constant types (one bit, a vector of bits) are its own (`slang_frontend.h`, from
// sv-elab 2026-11-24); the conversions to and from nets are in ir.cc.
namespace slang_frontend {
enum Trit : uint8_t;
class TritVector;
}  // namespace slang_frontend

namespace ir {

using NetId = uint32_t;

inline constexpr NetId kZero = 0;
inline constexpr NetId kOne = 1;
inline constexpr NetId kUndef = 2;

struct Value;

// One bit of a signal: a net id. Default-constructed it is the constant x.
struct Net {
  NetId raw_;

  Net() : raw_(kUndef) {}
  Net(NetId n) : raw_(n) {}
  // The constant net of a bit (its state is the id).
  Net(slang_frontend::Trit t);

  NetId raw() const { return raw_; }
  // The bit a net stands for; a graph net reads as x.
  slang_frontend::Trit as_trit() const;
  Value repeat(uint64_t width);

  bool operator==(Net o) const { return raw_ == o.raw_; }
  bool operator!=(Net o) const { return raw_ != o.raw_; }
};

// A writable reference to one bit of a value.
class NetProxy {
  std::vector<NetId>& nets_;
  size_t idx_;

 public:
  NetProxy(std::vector<NetId>& nets, size_t i) : nets_(nets), idx_(i) {}
  operator Net() const { return Net(nets_[idx_]); }
  NetProxy& operator=(Net n) {
    nets_[idx_] = n.raw_;
    return *this;
  }
  NetProxy& operator=(const NetProxy& o) {
    nets_[idx_] = o.nets_[o.idx_];
    return *this;
  }
  bool operator==(Net n) const { return Net(*this) == n; }
  bool operator!=(Net n) const { return Net(*this) != n; }
  slang_frontend::Trit as_trit() const { return Net(*this).as_trit(); }
};

// A signal of any width: nets, least significant first.
struct Value {
  std::vector<NetId> nets_;

  Value() = default;
  Value(Net bit) : nets_{bit.raw_} {}
  // Bits written most significant first, as in `{a, b}`.
  Value(std::initializer_list<Net> parts) {
    nets_.reserve(parts.size());
    for (auto it = parts.end(); it != parts.begin();) {
      --it;
      nets_.push_back(it->raw_);
    }
  }
  // A constant: one constant net per bit.
  Value(const slang_frontend::TritVector& c);
  // Concatenation written most significant part first, as in `{a, b}`.
  Value(std::initializer_list<Value> parts) {
    for (auto it = parts.end(); it != parts.begin();) {
      --it;
      nets_.insert(nets_.end(), it->nets_.begin(), it->nets_.end());
    }
  }

  uint64_t size() const { return nets_.size(); }
  uint64_t width() const { return nets_.size(); }
  bool empty() const { return nets_.empty(); }

  Net operator[](uint64_t i) const { return Net(nets_[i]); }
  NetProxy operator[](uint64_t i) { return NetProxy(nets_, i); }

  Value extract(uint64_t offset, uint64_t width) const {
    Value r;
    r.nets_.assign(nets_.begin() + offset, nets_.begin() + offset + width);
    return r;
  }
  Value extract_end(uint64_t offset) const { return extract(offset, nets_.size() - offset); }
  void append(Net bit) { nets_.push_back(bit.raw_); }
  void append(slang_frontend::Trit t) { nets_.push_back(Net(t).raw_); }
  void append(const NetProxy& p) { nets_.push_back(Net(p).raw_); }
  void append(Value other) { nets_.insert(nets_.end(), other.nets_.begin(), other.nets_.end()); }
  void remove(uint64_t index, uint64_t width = 1) {
    nets_.erase(nets_.begin() + index, nets_.begin() + index + width);
  }
  Value repeat(uint64_t count) const {
    Value r;
    r.nets_.reserve(nets_.size() * count);
    for (uint64_t i = 0; i < count; i++) r.nets_.insert(r.nets_.end(), nets_.begin(), nets_.end());
    return r;
  }
  // Truncate to `width`, or widen with zeros (with the top bit when signed and not empty).
  void extend_u0(uint64_t width, bool is_signed = false) {
    if (width < nets_.size()) {
      nets_.resize(width);
      return;
    }
    const NetId fill = is_signed && !nets_.empty() ? nets_.back() : kZero;
    nets_.resize(width, fill);
  }
  Net msb() const { return Net(nets_.back()); }
  void reserve(uint64_t n) { nets_.reserve(n); }

  bool is_fully_const() const {
    for (NetId n : nets_)
      if (n > kUndef) return false;
    return true;
  }
  bool is_fully_def() const {
    for (NetId n : nets_)
      if (n != kZero && n != kOne) return false;
    return true;
  }
  bool is_fully_zero() const {
    for (NetId n : nets_)
      if (n != kZero) return false;
    return true;
  }
  bool is_fully_ones() const {
    for (NetId n : nets_)
      if (n != kOne) return false;
    return true;
  }

  Net as_net() const {
    assert(nets_.size() == 1);
    return Net(nets_[0]);
  }
  // Every net as a bit, graph nets reading as x.
  slang_frontend::TritVector as_const() const;
  // True when any bit is the constant 1.
  bool as_bool() const {
    for (NetId n : nets_)
      if (n == kOne) return true;
    return false;
  }

  struct const_iterator {
    using iterator_category = std::input_iterator_tag;
    using value_type = Net;
    using difference_type = std::ptrdiff_t;
    using pointer = const Net*;
    using reference = Net;

    std::vector<NetId>::const_iterator it;
    Net operator*() const { return Net(*it); }
    const_iterator& operator++() {
      ++it;
      return *this;
    }
    const_iterator operator++(int) {
      const_iterator t = *this;
      ++it;
      return t;
    }
    bool operator==(const const_iterator& o) const { return it == o.it; }
    bool operator!=(const const_iterator& o) const { return it != o.it; }
  };
  const_iterator begin() const { return {nets_.begin()}; }
  const_iterator end() const { return {nets_.end()}; }

  bool operator==(const Value& o) const { return nets_ == o.nets_; }
  bool operator!=(const Value& o) const { return nets_ != o.nets_; }
};

inline Value Net::repeat(uint64_t width) { return Value(*this).repeat(width); }

}  // namespace ir

#endif  // VYGES_SLANG_ELAB_IR_H

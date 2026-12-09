// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Vyges
//
// The conversions between nets and the frontend's constant types (`Trit`, `TritVector`, declared
// in `slang_frontend.h`): a constant bit is the net whose id is its state (0, 1, x = 2); any other
// net reads as x.
#include "ir.h"

#include <vector>

#include "slang_frontend.h"

namespace ir {

Net::Net(slang_frontend::Trit t) : raw_(t == slang_frontend::S0 ? kZero : t == slang_frontend::S1 ? kOne : kUndef) {}

slang_frontend::Trit Net::as_trit() const {
  if (raw_ == kZero) return slang_frontend::S0;
  if (raw_ == kOne) return slang_frontend::S1;
  return slang_frontend::Sx;
}

Value::Value(const slang_frontend::TritVector& c) {
  nets_.reserve(c.size());
  for (slang_frontend::Trit t : c) nets_.push_back(Net(t).raw_);
}

slang_frontend::TritVector Value::as_const() const {
  std::vector<slang_frontend::Trit> bits;
  bits.reserve(nets_.size());
  for (NetId n : nets_) bits.push_back(Net(n).as_trit());
  return slang_frontend::TritVector(bits);
}

}  // namespace ir

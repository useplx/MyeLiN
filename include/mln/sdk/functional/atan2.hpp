#pragma once
#include "mln/sdk/functional/binary.hpp"

#include <stdexcept>
namespace Mln::Sdk::Functional {
    class Atan2 : public Binary<Kind::Atan2> {
        public:
            Atan2(Tensor left, Tensor right)
                : Binary<Kind::Atan2>(std::move(left), std::move(right)) {
                if ((lhs.dtype && (*lhs.dtype == DType::Complex64 ||
                                   *lhs.dtype == DType::Complex128)) ||
                    (rhs.dtype && (*rhs.dtype == DType::Complex64 ||
                                   *rhs.dtype == DType::Complex128)))
                    throw std::invalid_argument("Atan2 is defined only for real-valued tensors");
            }
    };
}

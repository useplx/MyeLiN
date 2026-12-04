#pragma once
#include "mln/sdk/operation.hpp"

namespace Mln::Sdk::Functional {
    template <Kind K> class Binary : public Operation::Of<K> {
        public:
            Tensor lhs, rhs;

            Binary(Tensor left, Tensor right) : lhs(std::move(left)), rhs(std::move(right)) {}

            std::vector<int64_t> signature() const override { return lhs.shape; }
            std::vector<std::optional<DType>> result_dtypes() const override {
                if constexpr (K == Kind::Equal || K == Kind::NotEqual || K == Kind::Greater ||
                              K == Kind::GreaterEqual || K == Kind::Less || K == Kind::LessEqual)
                    return {DType::Boolean};
                return {lhs.dtype};
            }
    };
}

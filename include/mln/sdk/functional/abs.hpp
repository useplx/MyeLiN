#pragma once
#include "mln/sdk/functional/unary.hpp"

namespace Mln::Sdk::Functional {
    class Abs : public Unary<Kind::Abs> {
        public:
            explicit Abs(Tensor input) : Unary<Kind::Abs>(std::move(input)) {}

            std::vector<std::optional<DType>> result_dtypes() const override {
                if (x.dtype == DType::Complex64)
                    return {DType::Float32};
                if (x.dtype == DType::Complex128)
                    return {DType::Float64};
                return {x.dtype};
            }
    };
}

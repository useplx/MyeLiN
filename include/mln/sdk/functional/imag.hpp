#pragma once

#include "mln/sdk/functional/unary.hpp"

namespace Mln::Sdk::Functional {
    class Imag : public Unary<Kind::Imag> {
        public:
            explicit Imag(Tensor input) : Unary<Kind::Imag>(std::move(input)) {}

            std::vector<std::optional<DType>> result_dtypes() const override {
                if (x.dtype == DType::Complex64)
                    return {DType::Float32};
                if (x.dtype == DType::Complex128)
                    return {DType::Float64};
                return {x.dtype};
            }
    };
}

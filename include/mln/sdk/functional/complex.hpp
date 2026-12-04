#pragma once

#include "mln/dtype.hpp"
#include "mln/sdk/operation.hpp"

#include <stdexcept>

namespace Mln::Sdk::Functional {
    class Complex : public Operation::Of<Kind::Complex> {
        public:
            Tensor real;
            Tensor imaginary;

            Complex(Tensor real_part, Tensor imaginary_part)
                : real(std::move(real_part)), imaginary(std::move(imaginary_part)) {
                if (real.shape != imaginary.shape)
                    throw std::invalid_argument("complex components must have matching shapes");
                if (real.dtype && imaginary.dtype && real.dtype != imaginary.dtype)
                    throw std::invalid_argument("complex components must have matching dtypes");
                if ((real.dtype && real.dtype != DType::Float32 && real.dtype != DType::Float64) ||
                    (imaginary.dtype && imaginary.dtype != DType::Float32 &&
                     imaginary.dtype != DType::Float64))
                    throw std::invalid_argument("complex components must be float32 or float64");
            }

            std::vector<int64_t> signature() const override { return real.shape; }

            std::vector<std::optional<DType>> result_dtypes() const override {
                if (real.dtype == DType::Float32 && imaginary.dtype == DType::Float32)
                    return {DType::Complex64};
                if (real.dtype == DType::Float64 && imaginary.dtype == DType::Float64)
                    return {DType::Complex128};
                return {std::nullopt};
            }
    };
}

#pragma once

#include "mln/dtype.hpp"
#include "mln/sdk/operation.hpp"

#include <stdexcept>

namespace Mln::Sdk::Functional {
    enum class FftType { Fft, Ifft, Rfft, Irfft };

    class Fft : public Operation::Of<Kind::Fft> {
        public:
            Tensor x;
            FftType type;
            std::vector<int64_t> lengths;

            Fft(Tensor input, FftType transform, std::vector<int64_t> fft_lengths)
                : x(std::move(input)), type(transform), lengths(std::move(fft_lengths)) {
                if (lengths.empty() || lengths.size() > x.shape.size())
                    throw std::invalid_argument("FFT length rank must be between one and input rank");
                for (int64_t length : lengths)
                    if (length <= 0)
                        throw std::invalid_argument("FFT lengths must be positive");

                const bool real_input = x.dtype == DType::Float32 || x.dtype == DType::Float64;
                const bool complex_input = x.dtype == DType::Complex64 ||
                                           x.dtype == DType::Complex128;
                if (x.dtype && ((type == FftType::Fft || type == FftType::Ifft)
                                    ? !complex_input
                                : type == FftType::Rfft ? !real_input
                                                       : !complex_input))
                    throw std::invalid_argument("FFT input dtype is incompatible with transform");
                if (type == FftType::Irfft && x.shape.back() >= 0 &&
                    x.shape.back() != lengths.back() / 2 + 1)
                    throw std::invalid_argument("IRFFT input extent must be N/2+1");
            }

            std::vector<int64_t> signature() const override {
                std::vector<int64_t> shape = x.shape;
                if (lengths.empty() || lengths.size() > shape.size())
                    return {};
                const std::size_t axis = shape.size() - lengths.size();
                for (std::size_t i = 0; i < lengths.size(); ++i)
                    shape[axis + i] = lengths[i];
                if (type == FftType::Rfft)
                    shape.back() = lengths.back() / 2 + 1;
                else if (type == FftType::Irfft)
                    shape.back() = lengths.back();
                return shape;
            }

            std::vector<std::optional<DType>> result_dtypes() const override {
                if (type == FftType::Rfft) {
                    if (x.dtype == DType::Float32)
                        return {DType::Complex64};
                    if (x.dtype == DType::Float64)
                        return {DType::Complex128};
                } else if (type == FftType::Irfft) {
                    if (x.dtype == DType::Complex64)
                        return {DType::Float32};
                    if (x.dtype == DType::Complex128)
                        return {DType::Float64};
                }
                return {x.dtype};
            }
    };
}

#pragma once

#include "mln/sdk/functional/reduce.hpp"

#include <algorithm>
#include <stdexcept>

namespace Mln::Sdk::Functional {
    class ReduceWindow : public Operation::Of<Kind::ReduceWindow> {
        public:
            Tensor x;
            Tensor initial;
            std::vector<int64_t> dimensions;
            std::vector<int64_t> strides;
            std::vector<int64_t> base_dilations;
            std::vector<int64_t> window_dilations;
            std::vector<int64_t> padding;
            Reduction reduction;

            ReduceWindow(Tensor input, Tensor initial_value, std::vector<int64_t> window_dimensions,
                         Reduction operation, std::vector<int64_t> window_strides = {},
                         std::vector<int64_t> input_dilations = {},
                         std::vector<int64_t> kernel_dilations = {},
                         std::vector<int64_t> edge_padding = {})
                : x(std::move(input)), initial(std::move(initial_value)),
                  dimensions(std::move(window_dimensions)), strides(std::move(window_strides)),
                  base_dilations(std::move(input_dilations)),
                  window_dilations(std::move(kernel_dilations)), padding(std::move(edge_padding)),
                  reduction(operation) {
                const auto rank = x.shape.size();
                if (dimensions.size() != rank || (!strides.empty() && strides.size() != rank) ||
                    (!base_dilations.empty() && base_dilations.size() != rank) ||
                    (!window_dilations.empty() && window_dilations.size() != rank) ||
                    (!padding.empty() && padding.size() != rank * 2))
                    throw std::invalid_argument("reduce-window attributes must match input rank");
                if (!initial.shape.empty() ||
                    (initial.dtype && x.dtype && initial.dtype != x.dtype))
                    throw std::invalid_argument("reduce-window initial value must be a scalar of input dtype");
            }

            std::vector<int64_t> signature() const override {
                std::vector<int64_t> output(x.shape.size());
                for (std::size_t axis = 0; axis < x.shape.size(); ++axis) {
                    if (x.shape[axis] == Tensor::Dynamic) {
                        output[axis] = Tensor::Dynamic;
                        continue;
                    }
                    const int64_t stride = strides.empty() ? 1 : strides[axis];
                    const int64_t base_dilation = base_dilations.empty() ? 1 : base_dilations[axis];
                    const int64_t window_dilation =
                        window_dilations.empty() ? 1 : window_dilations[axis];
                    if (stride <= 0 || base_dilation <= 0 || window_dilation <= 0 ||
                        dimensions[axis] <= 0)
                        throw std::invalid_argument("reduce-window dimensions and strides must be positive");
                    const int64_t input_extent = x.shape[axis] == 0
                                                     ? 0
                                                     : (x.shape[axis] - 1) * base_dilation + 1;
                    const int64_t window_extent = (dimensions[axis] - 1) * window_dilation + 1;
                    const int64_t low = padding.empty() ? 0 : padding[2 * axis];
                    const int64_t high = padding.empty() ? 0 : padding[2 * axis + 1];
                    const int64_t numerator = input_extent + low + high - window_extent;
                    int64_t quotient = numerator / stride;
                    if (numerator < 0 && numerator % stride != 0)
                        --quotient;
                    output[axis] = std::max<int64_t>(0, quotient + 1);
                }
                return output;
            }

            std::vector<std::optional<DType>> result_dtypes() const override { return {x.dtype}; }
    };
}

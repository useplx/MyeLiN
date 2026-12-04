#pragma once
#include "mln/sdk/module.hpp"
#include "mln/sdk/tensor.hpp"

namespace Mln::Sdk::Nn {
    class GELU : public Module {
        public:
            GELU() = default;
            Tensor forward(const Tensor &x);
            std::vector<Tensor> forward(std::span<const Tensor> inputs) override {
                require_input_count(inputs, 1);
                return {forward(inputs[0])};
            }
    };
}

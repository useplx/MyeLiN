#pragma once

#include <mln/sdk/functional/subtract.hpp>
#include <mln/sdk/module.hpp>
#include <mln/sdk/tensor.hpp>

#include <vector>

namespace Mln::Sdk::Nn {
    class Subtract : public Module {
        public:
            std::vector<Tensor> forward(std::span<const Tensor> inputs) override {
                require_min_input_count(inputs, 2);
                Tensor result = inputs[0];
                for (std::size_t i = 1; i < inputs.size(); ++i)
                    result = operations.insert<Functional::Subtract>(result, inputs[i]);
                return {std::move(result)};
            }

            template <typename... Ts> Tensor forward(const Ts &...tensors) {
                std::vector<Tensor> args{tensors...};

                Tensor result = args[0];

                for (size_t i = 1; i < args.size(); ++i)
                    result = operations.insert<Functional::Subtract>(result, args[i]);

                return result;
            }
    };
}

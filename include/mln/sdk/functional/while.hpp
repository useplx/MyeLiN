#pragma once

#include "mln/sdk/functional/input.hpp"
#include "mln/sdk/operations.hpp"

#include <functional>
#include <stdexcept>
#include <utility>

namespace Mln::Sdk::Functional {
    class While : public Operation::Of<Kind::While> {
        public:
            Tensor initial;
            Operations condition;
            Operations body;
            Tensor condition_argument;
            Tensor body_argument;
            Tensor condition_result;
            Tensor body_result;

            template <typename Condition, typename Body>
            While(Tensor initial_value, Condition &&build_condition, Body &&build_body)
                : initial(std::move(initial_value)) {
                condition_argument = condition.insert<Input>();
                condition_argument.shape = initial.shape;
                condition_argument.dtype = initial.dtype;
                body_argument = body.insert<Input>();
                body_argument.shape = initial.shape;
                body_argument.dtype = initial.dtype;

                condition_result = std::invoke(std::forward<Condition>(build_condition),
                                               condition, condition_argument);
                body_result = std::invoke(std::forward<Body>(build_body), body, body_argument);

                if (condition_result.dtype != DType::Boolean || !condition_result.shape.empty())
                    throw std::invalid_argument("while condition must be a scalar boolean tensor");
                if (body_result.shape != initial.shape || body_result.dtype != initial.dtype)
                    throw std::invalid_argument("while body must preserve state shape and dtype");
            }

            void set_policy_path(std::string path) {
                condition.set_policy_path(path);
                body.set_policy_path(std::move(path));
            }

            std::vector<int64_t> signature() const override { return initial.shape; }
            std::vector<std::optional<DType>> result_dtypes() const override {
                return {initial.dtype};
            }
    };
}

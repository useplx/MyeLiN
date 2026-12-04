#pragma once

#include "mln/sdk/operations.hpp"

#include <functional>
#include <stdexcept>
#include <utility>

namespace Mln::Sdk::Functional {
    class If : public Operation::Of<Kind::If> {
        public:
            Tensor predicate;
            Operations true_branch;
            Operations false_branch;
            Tensor true_result;
            Tensor false_result;

            template <typename True, typename False>
            If(Tensor condition, True &&on_true, False &&on_false)
                : predicate(std::move(condition)),
                  true_result(std::invoke(std::forward<True>(on_true), true_branch)),
                  false_result(std::invoke(std::forward<False>(on_false), false_branch)) {
                if (predicate.dtype != DType::Boolean || !predicate.shape.empty())
                    throw std::invalid_argument("if predicate must be a scalar boolean tensor");
                if (true_result.shape != false_result.shape ||
                    true_result.dtype != false_result.dtype)
                    throw std::invalid_argument("if branch result shape and dtype must match");
            }

            void set_policy_path(std::string path) {
                true_branch.set_policy_path(path);
                false_branch.set_policy_path(std::move(path));
            }

            std::vector<int64_t> signature() const override { return true_result.shape; }
            std::vector<std::optional<DType>> result_dtypes() const override {
                return {true_result.dtype};
            }
    };
}

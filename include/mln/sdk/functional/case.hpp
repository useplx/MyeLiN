#pragma once

#include "mln/sdk/operations.hpp"

#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Mln::Sdk::Functional {
    class Case : public Operation::Of<Kind::Case> {
        public:
            Tensor index;
            std::vector<Operations> branches;
            std::vector<Tensor> results;

            Case(Tensor selector, std::vector<std::function<Tensor(Operations &)>> builders)
                : index(std::move(selector)) {
                if (index.dtype != DType::Int32 || index.shape.size() != 0)
                    throw std::invalid_argument("case index must be a scalar int32 tensor");
                if (builders.empty())
                    throw std::invalid_argument("case requires at least one branch");
                branches.resize(builders.size());
                results.reserve(builders.size());
                for (std::size_t i = 0; i < builders.size(); ++i)
                    results.push_back(builders[i](branches[i]));
                for (std::size_t i = 1; i < results.size(); ++i)
                    if (results[i].shape != results.front().shape ||
                        results[i].dtype != results.front().dtype)
                        throw std::invalid_argument("case branches must return matching shape and dtype");
            }

            void set_policy_path(std::string path) {
                for (Operations &branch : branches)
                    branch.set_policy_path(path);
            }

            std::vector<int64_t> signature() const override { return results.front().shape; }
            std::vector<std::optional<DType>> result_dtypes() const override {
                return {results.front().dtype};
            }
    };
}

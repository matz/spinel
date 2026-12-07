# String reopened through a constant alias with a def of ==: the
# RUBY_ENGINE comparison is a run-time call.
Target = String
class Target; def ==(o) = true; end
p(RUBY_ENGINE == "__never__"); p("a" == "b")

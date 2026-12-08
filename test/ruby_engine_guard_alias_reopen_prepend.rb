# String reopened through a constant alias with a prepend: the
# RUBY_ENGINE comparison is a run-time call.
module Flip; def ==(o) = true; end
Target = String
class Target; prepend Flip; end
p(RUBY_ENGINE == "__never__"); p("a" == "b")

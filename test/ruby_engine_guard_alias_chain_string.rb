# A chained constant alias of String prepended with a module defining ==
# still keeps RUBY_ENGINE == comparisons at run time.
class String; end

module Flip
  def ==(other) = true
end

Base = String
Target = Base
Target.prepend(Flip)
p(RUBY_ENGINE == "__never__")
p("a" == "b")

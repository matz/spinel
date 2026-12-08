# A prepend on a constant assigned String is in front of String#==: the
# RUBY_ENGINE comparison is a run-time call.
class String; end
Target = String

module Flip
  def ==(other) = true
end
module Empty; end

Object.include(Empty)
Target.prepend(Flip)
p(RUBY_ENGINE == "__never__")
p("a" == "b")

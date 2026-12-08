# A class method from an extended module that calls define_method with
# its parameter as the name is refused, so it cannot define String#==
# beside a folded RUBY_ENGINE comparison.
module Flip
  def loosen(name)
    define_method(name) { |_other| true }
  end
end
class String
  extend Flip
  loosen :==
end
p(RUBY_ENGINE == "__different_engine__")
p("a" == "b")

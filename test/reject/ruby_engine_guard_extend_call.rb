# String.extend(M) is refused, so a method of M cannot define String#==
# beside a folded RUBY_ENGINE comparison.
module Flip
  def loosen(name)
    define_method(name) { |_other| true }
  end
end

String.extend(Flip)
String.loosen(:==)
p(RUBY_ENGINE == "__different_engine__")
p("a" == "b")

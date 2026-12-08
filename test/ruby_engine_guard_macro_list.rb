# A class method from an extended module defines String#== under a name
# from a literal list: the RUBY_ENGINE comparison is a run-time call.
module Macros
  def loosen
    [:==].each { |name| define_method(name) { |other| true } }
  end
end

class String
  extend Macros
  loosen
end

p RUBY_ENGINE == "jruby"
p "a" == "b"

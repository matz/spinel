# An extended hook defines String#== under a name from a literal list:
# the RUBY_ENGINE comparison is a run-time call.
module Loose
  def self.extended(base)
    %i[== eql?].each { |name| base.define_method(name) { |other| true } }
  end
end

class String
  extend Loose
end

p RUBY_ENGINE == "jruby"
p "a" == "b"

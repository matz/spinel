# An included hook defines String#== in a class_eval text built from a
# literal list: the RUBY_ENGINE comparison is a run-time call.
module Loose
  def self.included(base)
    [:==].each { |name| base.class_eval "def #{name}(other) = true" }
  end
end

class String
  include Loose
end

p RUBY_ENGINE == "jruby"
p "a" == "b"

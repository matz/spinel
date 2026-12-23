module Loose
  def self.included(base)
    [:==].each { |name| base.define_method(name) { |other| true } }
  end
end
class String
  include Loose
end
p RUBY_ENGINE == "jruby"
p "a" == "b"

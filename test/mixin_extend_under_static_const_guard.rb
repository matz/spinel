# A feature-hook mixin guarded by `const_defined?` on the module (self): the
# guard is a compile-time-decidable predicate, since the module either declares
# the named constant or does not. The folding reads it as no condition where the
# constant is present, so the extend under it is spliced; where it is absent the
# guard stays and nothing is mixed, as CRuby does. This is the shape
# ActiveSupport::Concern's `included` hook uses to install its class methods only
# when a ClassMethods module is present.

module Greetable
  def self.included(base)
    base.extend(ClassMethods) if const_defined?(:ClassMethods)
  end
  module ClassMethods
    def banner = "GREET"
  end
  def hello = "hi"
end

module Plain
  def self.included(base)
    base.extend(ClassMethods) if const_defined?(:ClassMethods)
  end
  def greet = "plain"
end

class Foo; include Greetable; end
class Bar; include Plain; end

puts Foo.banner
puts Foo.new.hello
puts Bar.new.greet
puts Bar.respond_to?(:banner)

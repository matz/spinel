module ClassMethods
  def banner = "TOP"
end
module Greetable
  def self.included(base)
    base.extend(ClassMethods) if const_defined?(:ClassMethods)
  end
end
class Foo; include Greetable; end
puts Foo.respond_to?(:banner)

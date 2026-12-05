# Object.const_get with a name made at run time returns a builtin class or
# module, as it returns a constant of the program (ActiveSupport's
# constantize).
module M
  class K
  end
  LIMIT = 3
end
String2 = 5
class Foo
  def self.bar = 1
  def baz = 2
end
def constantize(name) = Object.const_get(name)
p constantize("M::K")
p constantize("String")
p constantize("Comparable")
p constantize(:Integer)
%w[Array Hash Float Symbol Range NilClass Kernel Enumerable Math File IO Object].each do |n|
  k = constantize(n)
  puts "#{n} #{k.name} #{k.class}"
end
p constantize("String").new("ab")
p constantize("Array").new(2, 0)
p constantize("Hash").new.size
p constantize("String") == String
p constantize("Comparable").instance_of?(Module)
p constantize("StandardError").new("m").message
p constantize("ArgumentError").ancestors.include?(StandardError)
begin
  raise constantize("ArgumentError"), "boom"
rescue => e
  p e.class, e.message
end
p constantize("Time").now.class
p constantize("Proc"), constantize("Errno")
p constantize("Thread") == Thread
p constantize("Foo").singleton_methods
p constantize("Foo").method_defined?(:baz), constantize("Foo").method_defined?(:upcase)
p constantize("String").method_defined?(:upcase), constantize("String").method_defined?(:baz)
p constantize("Comparable").method_defined?(:between?)
p constantize("Comparable").public_method_defined?(:clamp)
p constantize("String").method_defined?(:between?, false)
p constantize("String2")
p constantize("M").const_get("LIMIT")
p constantize("ARGV").class
p constantize("RUBY_VERSION").class
p((constantize("Nope") rescue [$!.class, $!.message]))
p((constantize("lower") rescue [$!.class, $!.message]))

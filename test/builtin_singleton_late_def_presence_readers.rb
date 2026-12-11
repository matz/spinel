# A reopened builtin's class method defined later is not there before its def:
# respond_to?, the singleton class's method_defined? and public_method_defined?,
# defined? and singleton_methods answer false (nil) until it runs, at the top
# level, in a block run at once and beside a call made before the def, on a
# builtin module or class alike. A name the builtin has stays there throughout.
def t = yield
p [Math.respond_to?(:mm), Math.singleton_class.method_defined?(:mm), Math.singleton_class.public_method_defined?(:mm), defined?(Math.mm), Math.singleton_methods.include?(:mm)]
p t { [Kernel.respond_to?(:mm), Kernel.singleton_class.method_defined?(:mm), Kernel.singleton_class.public_method_defined?(:mm), defined?(Kernel.mm), Kernel.singleton_methods.include?(:mm)] }
p [Comparable.respond_to?(:mm), Comparable.singleton_class.method_defined?(:mm), Comparable.singleton_class.public_method_defined?(:mm), defined?(Comparable.mm), Comparable.singleton_methods.include?(:mm)]
p t { [Integer.respond_to?(:mm), Integer.singleton_class.method_defined?(:mm), Integer.singleton_class.public_method_defined?(:mm), defined?(Integer.mm), Integer.singleton_methods.include?(:mm)] }
p [Struct.respond_to?(:mm), Struct.singleton_class.method_defined?(:mm), Struct.singleton_class.public_method_defined?(:mm), defined?(Struct.mm), Struct.singleton_methods.include?(:mm)]
p t { [Process.respond_to?(:mm), Process.singleton_class.method_defined?(:mm), Process.singleton_class.public_method_defined?(:mm), defined?(Process.mm), Process.singleton_methods.include?(:mm)] }
p((Comparable.mm(1) rescue $!.class), (Integer.mm(1) rescue $!.class), Math.respond_to?(:sqrt))
module Math
  def self.mm(*a) = [:math, a]
end
module Kernel
  def self.mm(*a) = [:kernel, a]
end
module Comparable
  def self.mm(*a) = [:comparable, a]
end
class Integer
  def self.mm(*a) = [:integer, a]
end
class Struct
  def self.mm(*a) = [:struct, a]
end
module Process
  def self.mm(*a) = [:process, a]
end
p [Math.respond_to?(:mm), Math.singleton_class.method_defined?(:mm), Math.singleton_class.public_method_defined?(:mm), defined?(Math.mm), Math.singleton_methods.include?(:mm)]
p t { [Kernel.respond_to?(:mm), Kernel.singleton_class.method_defined?(:mm), Kernel.singleton_class.public_method_defined?(:mm), defined?(Kernel.mm), Kernel.singleton_methods.include?(:mm)] }
p [Comparable.respond_to?(:mm), Comparable.singleton_class.method_defined?(:mm), Comparable.singleton_class.public_method_defined?(:mm), defined?(Comparable.mm), Comparable.singleton_methods.include?(:mm)]
p t { [Integer.respond_to?(:mm), Integer.singleton_class.method_defined?(:mm), Integer.singleton_class.public_method_defined?(:mm), defined?(Integer.mm), Integer.singleton_methods.include?(:mm)] }
p [Struct.respond_to?(:mm), Struct.singleton_class.method_defined?(:mm), Struct.singleton_class.public_method_defined?(:mm), defined?(Struct.mm), Struct.singleton_methods.include?(:mm)]
p t { [Process.respond_to?(:mm), Process.singleton_class.method_defined?(:mm), Process.singleton_class.public_method_defined?(:mm), defined?(Process.mm), Process.singleton_methods.include?(:mm)] }
p [Math, Kernel, Comparable, Integer, Struct, Process].map { |m| m.mm(2) }, Math.respond_to?(:sqrt)

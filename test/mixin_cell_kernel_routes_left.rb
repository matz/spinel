# Kernel brought into a class under BasicObject where the record cannot
# tell whether it ran keeps its cell: a module of the program that includes
# Kernel, included under a condition the run decides (taken or not), an
# include in a block, and a class method's include. Only an include of
# Kernel itself under such a condition is refused.
module KM
  include ::Kernel
end
class A < BasicObject
  include ::KM if ::ARGV.empty?
  def to_s = super
end
class B < BasicObject
  1.times { include ::Kernel }
  def to_s = super
end
class C < BasicObject
  def self.mix = include(::Kernel)
  mix if ::ARGV.empty?
  def to_s = super
end
class D < BasicObject
  include ::KM if ::ARGV.size > 5
  def to_s = super
end
def attempt
  p yield
rescue NoMethodError
  puts "NoMethodError"
end
attempt { A.new.to_s.start_with?("#<A") }
attempt { B.new.to_s.start_with?("#<B") }
attempt { C.new.to_s.start_with?("#<C") }
attempt { D.new.to_s.start_with?("#<D") }

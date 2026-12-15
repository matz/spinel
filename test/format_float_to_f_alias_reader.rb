# Float directives convert a user object through a #to_f made by alias,
# alias_method or attr_reader, with no def of the name in the program.
class AL
  def conv = 1.25
  alias to_f conv
end
class AM
  def conv = 3.5
  alias_method :to_f, :conv
end
class AR
  attr_reader :to_f
  def initialize(v = 9.5) = @to_f = v
end
class AR2 < AR
end
class AI
  attr_reader :to_f
  def initialize(v) = @to_f = v
end
class AN
  attr_reader :to_f
  def set(v) = @to_f = v
end
class NO; end
puts sprintf("%g %g", AL.new, AM.new)
puts format("%f", AL.new)
puts format("%.2f|%e", AR.new, AR2.new(0.5))
puts "%.1f" % AR.new(2.25)
puts "%8.3f|" % [AM.new]
def try
  yield
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
try { puts format("%f", AI.new(3)) }
try { puts format("%f", AI.new("x")) }
try { puts format("%f", AN.new) }
n = AN.new
n.set(4.5)
try { puts format("%f", n) }
try { puts format("%f", NO.new) }
objs = [AL.new, AM.new, AR.new, AR2.new(7.0), 2, 1.5]
objs.each { |o| puts format("%.3f", o) }
puts Float(AL.new), Float(AR.new)

# An inherited alias reads the original field. An override wins on its subclass.
class Price
  attr_reader :amount
  alias to_f amount
  def initialize = @amount = 2.5
end
class InheritedPrice < Price; end
class FixedPrice < Price
  def to_f = 3.25
end
p Float(InheritedPrice.new), Float(FixedPrice.new)

# Binding a Float to a boxed-self method wrote NULL into the self slot: the
# payload word cannot carry a double, and the bound call then ran with a
# nil self. The bind keeps the receiver's whole box in a cell the collector
# marks, so the value and its tag both survive.
class Object
  def itself2 = self
end

v = [1.5, 3][ARGV.length]
m = Object.instance_method(:itself2).bind(v)
p m.call

# the receiver survives in the Method alone, past later allocations
ms = [m]
3000.times { |i| "x#{i}y".length }
p ms[0].call

class Numeric
  def plus_two = self + 2
end

w = [1.5, 3][ARGV.length]
p Numeric.instance_method(:plus_two).bind(w).call

# two binds of one Float are equal and hash alike; of two Floats are not
u = Object.instance_method(:itself2)
p u.bind(v) == u.bind([1.5, 3][ARGV.length])
p u.bind(v) == u.bind([2.5, 3][ARGV.length])
p u.bind(v).hash == u.bind([1.5, 3][ARGV.length]).hash

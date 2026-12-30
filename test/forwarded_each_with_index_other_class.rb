# each_with_index forwarded with a splat, in a program where another class has a
# method of the name that takes a rest (extend Enumerable makes one): the
# receiver is never that class, but its method left the call with no arm
# (NoMethodError), or the arm assigned an Enumerator to a boxed value and the C
# did not build.
class Own
  extend Enumerable
  def self.each
    yield 7
  end
end
p Own.map { |x| x }

class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end

def report(e)
  p e
  p e.size
  p e.first(2)
  p e.next, e.next
rescue TypeError => x
  puts "TypeError: #{x.message}"
end

VALUES = [1..4, 1...4, 1..3, [3, 4]]
VALUES.each { |v| report(Fwd.new(v).each_with_index) }
p Fwd.new([5, 6]).each_with_index.map { |x, i| i }

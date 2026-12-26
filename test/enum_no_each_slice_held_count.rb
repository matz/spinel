# A blockless each_slice or each_cons on an Enumerable with no each, its
# count an expression that runs code first: the Enumerator still inspects
# as the call, with the count the expression gave.
class Box
  include Enumerable
end
n = 2
e = Box.new.each_slice((Object.new; n))
p e.inspect.include?("each_slice(2)")
c = Box.new.each_cons((n += 1; n))
p c.inspect.include?("each_cons(3)"), n

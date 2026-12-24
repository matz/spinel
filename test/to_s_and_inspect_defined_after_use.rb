# A program class's to_s or inspect defined after an object of it has been
# shown: before the def, Kernel's text answers, the call and the implicit
# ones (interpolation, join) alike.
class P
end
x = P.new
puts x.to_s.start_with?("#<P")
puts "#{x}".start_with?("#<P")
puts [x].join.start_with?("#<P")
class P
  def to_s = "late"
end
puts x.to_s, "#{x}", [x].join

class Q
end
y = Q.new
puts y.inspect.start_with?("#<Q")
class Q
  def inspect = "lateq"
end
p y
puts y.inspect

class H
  def go
    def to_s = "own"
  end
end
h = H.new
puts h.to_s.start_with?("#<H")
h.go
puts h.to_s

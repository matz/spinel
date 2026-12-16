# A method no call reaches keeps its parameters untyped, and so the locals
# it derives from them. Its calls do not widen the methods they name: sq
# and tw keep the Integer their live calls give them. --warn-widen does not
# name the unreached methods' untyped parameters: the C has no function for
# them.
DEBUG = false

def sq(x)
  x * x
end

def tw(a) = a + 1

def unused(n)
  y = n + 1
  [1, 2].each { |e| z = e + n; tw(z) }
  sq(y)
end

def debug_only(n)
  w = n * 2
  tw(w)
end
debug_only(4) if DEBUG

puts sq(3)
puts tw(5)

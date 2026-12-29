# Multiple assignment entering partial target movement when the moved
# builtin-reopen setter is in the splat rest slot (`*t.other`) alongside
# an unmovable nested target such as `(a, bx.x)` or `(A, b)`.

class Box
  attr_accessor :x
end

class Thread
  attr_accessor :other
  attr_accessor :tail
end

bx = Box.new
t = Thread.current

(a, bx.x), *t.other = [1, 2], 3, 4
p [a, bx.x, t.other]

(A, b), *t.other = [10, 20], 30, 40
p [A, b, t.other]

(c, bx.x), *t.other, d = [5, 6], 7, 8, 9
p [c, bx.x, t.other, d]

(e, bx.x), *t.other, t.tail = [11, 12], 13, 14, 15
p [e, bx.x, t.other, t.tail]

def inside_method
  bx = Box.new
  t = Thread.current
  (x, bx.x), *t.other = [100, 200], 300, 400
  [x, bx.x, t.other]
end

p inside_method

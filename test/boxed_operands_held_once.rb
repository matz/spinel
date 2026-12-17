# Later operands can allocate. Each held receiver and bound runs once, in order.
def mark(i, v)
  puts i
  v
end
def bounded(x, lo, hi)
  mark(1, x).clamp(mark(2, lo), mark(3, hi))
end
p bounded(2**80, -(2**88), 2**79)
p bounded(0.25, 0.5, 2.5)
s = ["abc", /foo/][0]
p mark(4, s).match?(mark(5, /a/))
p mark(6, s) =~ mark(7, /b/)
r = [(1..3), nil][0]
p mark(8, r).overlap?(mark(9, (3..5)))

# A splice's index that runs code runs before the value, as Ruby runs a
# call's operands: the receiver, the index (a Range, or a start and a
# length), then the value. The splice built its value first, so in
# `oa(b)[orr(r)] = oi(0)` the value's call ran ahead of the Range's.
$t = []
def oa(v) = ($t << 1; v)
def op(v) = ($t << 1; v)
def os(v) = ($t << 1; v)
def of(v) = ($t << 1; v)
def orr(v) = ($t << 2; v)
def oi(v) = ($t << 3; v)
def ol(v) = ($t << 4; v)
def run(r)
  b = [1, 2, 3, 4, 5]
  oa(b)[orr(r)] = oi(0)
  oa(b)[orr(1), ol(2)] = oi(7)
  oa(b)[orr(0), ol(1)] = oi([8, 9])
  x = (oa(b)[orr(r)] = oi(6))
  pa = [1, "a", :s, 2.0]
  op(pa)[orr(r)] = oi("z")
  op(pa)[orr(0), ol(1)] = oi([nil])
  ss = %w[a b c d]
  os(ss)[orr(r)] = oi("q")
  fs = [1.0, 2.0, 3.0]
  of(fs)[orr(0), ol(2)] = oi(5.5)
  p b, x, pa, ss, fs
end
run(1..2)
run(0...1)
run(1..2.5)
p $t
# a value of the element's own type, which the typed splice takes as is
def ok(v) = ($t << 1; v)
def ork(v) = ($t << 2; v)
def ov(v) = ($t << 3; v)
def typed(r)
  b = [1, 2, 3, 4, 5]
  ok(b)[ork(r)] = ov(0)
  b
end
$t = []
p typed(1..2), typed(1..2.5), $t

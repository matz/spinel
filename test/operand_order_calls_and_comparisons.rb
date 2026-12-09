# Operand evaluation order and single-evaluation for Time/Range comparisons,
# reopened builtin methods, bare rest+post calls, builtin-subclass arguments,
# minmax(n), range each_cons/each_slice, Proc safe-nav, and runtime visibility.
$log = []
def mark(n, v)
  $log << n
  v
end

# Time comparisons against non-Time operands evaluate receiver then argument.
t = Time.utc(2026, 7, 16, 13, 45, 30)
$log.clear
r_eq = mark(1, t) == mark(2, 5)
p [$log, r_eq]

$log.clear
r_ne = mark(1, t) != mark(2, 5)
p [$log, r_ne]

$log.clear
r_cmp = mark(1, t) <=> mark(2, 5)
p [$log, r_cmp]

$log.clear
r_lt = begin
  mark(1, t) < mark(2, 5)
rescue ArgumentError
  :arg_err
end
p [$log, r_lt]

$log.clear
r_add = begin
  mark(1, t) + mark(2, "bad")
rescue TypeError
  :type_err
end
p [$log, r_add]

# String Range === and cover? on non-String, Integer Range eql?(FloatRange),
# and Integer Range cover?(StringRange) evaluate receiver then argument.
$log.clear
p [$log, (mark(1, "A".."C") === mark(2, 20))]
$log.clear
p [$log, mark(1, "a".."z").cover?(mark(2, 5))]
$log.clear
p [$log, mark(1, 1..5).eql?(mark(2, 1.0..5.0))]
$log.clear
p [$log, mark(1, 1..5).cover?(mark(2, "a".."c"))]

# Reopened Time method evaluates receiver before argument.
class Time
  def custom_sub(x) = to_i - x
end
$log.clear
p [$log, mark(1, t).custom_sub(mark(2, 30)) - t.to_i]

# Top-level def with rest + post parameter evaluates arguments left to right.
def rest_post(a, b, *mid, last)
  [a, b, mid, last]
end
$log.clear
p [$log, rest_post(mark(1, 1), mark(2, 2), mark(3, 3), mark(4, 4), mark(5, "z"))]

# Builtin subclass argument must not evaluate ahead of receiver.
class MyArr < Array; end
class MyStr < String; end

$log.clear
p [$log, mark(1, [1]) + mark(2, MyArr.new([4]))]
$log.clear
p [$log, mark(1, "hi") == mark(2, MyStr.new("hi"))]

# Enumerable#max(n) / min(n) with block evaluates receiver before n.
arr = [3, 1, 2]
$log.clear
p [$log, mark(1, arr).max(mark(2, 2)) { |a, b| a <=> b }]
$log.clear
p [$log, mark(1, arr).min(mark(2, 2)) { |a, b| a <=> b }]

# Range#each_cons / each_slice evaluates receiver once, before size.
$log.clear
r_cons = mark(1, 1..4).each_cons(mark(2, 2)) { |s| s }
p [$log, r_cons]
$log.clear
r_slice = mark(1, 1..4).each_slice(mark(2, 2)) { |s| s }
p [$log, r_slice]

# Safe navigation on a nil Proc skips argument evaluation.
class Hook
  def initialize = @cb = nil
  def set(p) = @cb = p
  def fire(x) = mark(1, @cb)&.call(mark(2, x))
end
h = Hook.new
$log.clear
p [$log, h.fire(10)]
h.set(->(v) { v * 2 })
$log.clear
p [$log, h.fire(10)]

# Runtime visibility change evaluates receiver and argument before raising.
class Gate
  def self.hide(n) = private(n)
  def greet(x) = "hi #{x}"
end
names = [:greet]
Gate.hide(names[0])
$log.clear
r_vis = begin
  mark(1, Gate.new).greet(mark(2, "ok"))
rescue NoMethodError
  :private_err
end
p [$log, r_vis]

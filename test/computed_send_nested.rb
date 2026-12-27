# Sends of names the program computes, nested in each other's receivers and
# arguments: each operand runs once, in order, whatever the depth.
class Box
  def initialize(v) = @v = v
  def add(x) = (log("add"); [@v, x])
  def two(x, y) = (log("two"); [x, y])
  def many(*x) = (log("many"); x + [@v])
  def keys(x = 0, k: 1, l: 2) = (log("keys"); [x, k, l])
  def same = (log("same"); self)
  def none = (log("none"); nil)
  def fail_with(x) = raise(ArgumentError, "bad #{x}")
  def adder(n) = (log("adder"); proc { |x| x + n })
  def each_one(x) = (log("each_one"); yield(x))
  def deep(n) = public_send(n, public_send(n, public_send(n, public_send(n, public_send(n, 1)))))
  def log(s) = puts(s)
end
def say(label, v)
  puts label
  v
end
def name(a, b) = a + b
def try
  p yield
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message[0, 40]}"
end
ADD = name("a", "dd")
TWO = name("tw", "o")
MANY = name("ma", "ny")
KEYS = name("ke", "ys")
SAME = name("sa", "me")
NONE = name("no", "ne")
FAIL = name("fail_", "with")
ADDER = name("ad", "der")
EACH = name("each_", "one")

def forms(o)
  puts "order"
  try { say("recv", o).public_send(say("name", ADD), o.send(say("inner", ADD), say("arg", 5))) }
  try { o.public_send(TWO, say("first", 1), o.public_send(ADD, 2)) }
  try { o.public_send(TWO, o.public_send(ADD, 1), say("last", 2)) }
  puts "rebound"
  try { n = ADD; o.public_send(n, (n = MANY; o.public_send(n, 5))) }
  try { w = o; w.public_send(ADD, (w = nil; o.public_send(MANY, 5))) }
  try { x = 1; o.public_send(TWO, x, (x = 2; o.public_send(ADD, x))) }
  puts "splat, keywords, block"
  try { o.public_send(MANY, 0, *o.public_send(MANY, 1, 2), 3) }
  try { o.public_send(KEYS, o.public_send(ADD, 1), k: say("k", 3), l: o.public_send(ADD, 4)) }
  try { o.public_send(EACH, o.public_send(EACH, 1) { |x| x + 1 }) { |x| x * 10 } }
  try { o.public_send(EACH, 1, &o.public_send(ADDER, 4)) }
  puts "raises"
  try { o.public_send(ADD, o.public_send(FAIL, 1)) }
  try { o.public_send(name("no_", "such"), o.public_send(ADD, 1)) }
  try { o.public_send(ADD, o.public_send(name("no_", "such"), 1)) }
  puts "safe navigation"
  try { o&.public_send(ADD, o&.public_send(ADD, 1)) }
  try { o.public_send(NONE)&.public_send(ADD, o.public_send(ADD, say("not run", 1))) }
  puts "receivers"
  try { o.public_send(SAME).public_send(say("n", SAME)).public_send(ADD, say("a", 1)) }
  try { o.public_send(SAME).public_send(ADD, o.public_send(SAME).public_send(ADD, 2)) }
end
forms(Box.new(7))
forms([Box.new("s"), 3][ARGV.size])

def by_default(o, x = o.public_send(ADD, o.public_send(MANY, 1))) = x
o = Box.new(0)
puts "places"
p by_default(o), by_default(o, 1)
i = 0
i += 1 while i < 2 && o.public_send(ADD, o.public_send(MANY, i))
p i
p([1, 2].map { |v| o.public_send(ADD, o.public_send(MANY, v)) })
begin
  begin
    raise "x"
  ensure
    p o.public_send(ADD, o.public_send(ADD, 1))
  end
rescue => e
  p e.message
end
walk = nil
walk = ->(n) { n == 0 ? [] : o.public_send(MANY, n, o.public_send(ADD, n), walk.(n - 1)) }
p walk.(3)
p defined?(o.public_send(ADD, o.public_send(ADD, 1)))
p o.deep(ADD)

# A splat is read ahead of a later operand that binds its variable again or
# changes its Array.
class Splat
  def a(*r, k: 0) = [:a, r, k]
  def b(*r, k: 0) = [:b, r, k]
  def inner(*) = 1
end
puts "splats"
s = Splat.new
n = :inner
m = :a
args = [:a]
p s.public_send(*args, k: (args = [:b]; s.public_send(n)))
args = [:a]
p s.public_send(*args, k: (args.replace([:b]); s.public_send(n)))
args = [:a]
p s.public_send(*args, &(args.replace([:b]); s.public_send(n); nil))
args = [7]
p s.public_send(m, *args, (args = [8]; s.public_send(n)))
args = [7]
p s.public_send(m, *args, (args.replace([8]); s.public_send(n)))
args = [7]
p s.public_send(m, *args, k: (args = [8]; s.public_send(n)))
args = [7]
p s.public_send(m, *args, k: (args.replace([8]); s.public_send(n)))
args = [7]
p s.public_send(m, (args = [8]; s.public_send(n)), *args)
args = [7]
p s.public_send(m, (args.replace([8]); s.public_send(n)), *args)
def splat_all(s, n, *) = s.public_send(*, k: s.public_send(n))
p splat_all(s, n, :a)
def splat_rest(s, n, m, *) = s.public_send(m, *, k: s.public_send(n))
p splat_rest(s, n, m, 4)

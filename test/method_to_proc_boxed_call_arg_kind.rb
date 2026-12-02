# A Method, or its Method#to_proc lambda, read back from a boxed slot (a
# local that may also be nil, an Array element) and called there with an
# argument of another kind than the method's visible calls pass: the
# parameter takes the value, and the body runs with it as in CRuby. Before,
# the lambda read the argument's bits as the parameter's type (a String came
# back as a large number, a Float as 0), and an Integer handed to a
# parameter a Float typed was turned into a Float.

def ident(a) = a
ident(1)

def twice(a) = a * 2
twice(1)

def pair(a, b) = [a, b]
pair(1, 2)

def opt(a, b = 0) = [a, b]
opt(1)

def halve(x) = x / 2
halve(1.0)

def add(a, b = 10) = a + b
add(1)

def rest(a, *more) = [a, more]
rest(1, 2)

def kw(a, x: 3) = [a, x]
kw(1, x: 2)

def up(s) = s.upcase
up("a")

def with_block(a, &b) = b.call(a)
with_block(1) { |v| v }

class Counter
  def initialize(n) = @n = n
  def plus(x) = @n + x
end
counter = Counter.new(3)
counter.plus(1)

pr = method(:ident).to_proc
pr = nil if ARGV.size > 99
p pr.call("s")
p pr.call([])
p pr.call(4)

mo = method(:ident)
mo = nil if ARGV.size > 99
p mo.call("m")

p [method(:ident).to_proc][0].call("s")
p [method(:ident).to_proc][0]["s"]
p [method(:ident).to_proc][0].call([])
p [method(:ident)][0].call("s")
p [method(:twice).to_proc][0].call(1.5)
p [method(:twice)][0].call(1.5)
p [method(:pair).to_proc][0].call(5.5, 6)
p [method(:opt).to_proc][0]["a", "b"]
p [method(:opt).to_proc][0].call("a", "b")
p [method(:halve)][0].call(3)
p [method(:halve).to_proc][0].call(3)
p [counter.method(:plus)][0].call(2.5)

p [method(:twice).to_proc][0].call(5)
p [method(:twice).to_proc][0][6]
p [method(:pair).to_proc][0].call(7, 8)
p [method(:opt).to_proc][0].call(1)
p [method(:add).to_proc][0].call(1)
p [method(:add).to_proc][0].call(1, 2)
p [method(:rest).to_proc][0].call(1, 2, 3)
p [method(:kw).to_proc][0].call(1, x: 9)
p [method(:kw).to_proc][0].call(1)
p [method(:up).to_proc][0].call("hi")
p [method(:with_block).to_proc][0].call(4) { |v| v * 10 }
p [counter.method(:plus).to_proc][0].call(4)
p [1, 2].map(&[method(:twice).to_proc][0])
begin
  [method(:twice).to_proc][0].call
rescue ArgumentError => e
  p e.message
end
begin
  [method(:pair).to_proc][0].call(1, 2, 3)
rescue ArgumentError => e
  p e.message
end

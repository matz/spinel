# A Method#to_proc lambda read back from a boxed slot (a local that may
# also be nil, an Array element) and called there. Arguments of the kinds
# the program's visible calls pass answer as CRuby does. An argument of
# another kind either answers as CRuby does or is refused with TypeError at
# the boundary, as the Method itself is; it is never read as the raw bits
# of the parameter's type.

def ident(a) = a
ident(1)

def twice(a) = a * 2
twice(1)

def pair(a, b) = [a, b]
pair(1, 2)

def opt(a, b = 0) = [a, b]
opt(1)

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

# Either CRuby's answer or the boundary's TypeError
def same_or_refused(want)
  got = yield
  got == want ? "ok" : "wrong: #{got.inspect}"
rescue TypeError
  "ok"
end

pr = method(:ident).to_proc
pr = nil if ARGV.size > 99
puts same_or_refused("s") { pr.call("s") }
puts same_or_refused([]) { pr.call([]) }
p pr.call(4)

puts same_or_refused("s") { [method(:ident).to_proc][0].call("s") }
puts same_or_refused("s") { [method(:ident).to_proc][0]["s"] }
puts same_or_refused([]) { [method(:ident).to_proc][0].call([]) }
puts same_or_refused(3.0) { [method(:twice).to_proc][0].call(1.5) }
puts same_or_refused([5.5, 6]) { [method(:pair).to_proc][0].call(5.5, 6) }
puts same_or_refused(["a", "b"]) { [method(:opt).to_proc][0]["a", "b"] }
puts same_or_refused(["a", "b"]) { [method(:opt).to_proc][0].call("a", "b") }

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

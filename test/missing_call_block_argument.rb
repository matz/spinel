# A call of a method that self does not have, given a block by `&`, raises NoMethodError where it runs, after its operands
$log = []
def t(x) = ($log << x; x)
class B
  def a1(&b) = nope(t(1), k: t(2), &b)
  def a2(&) = nope(&)
  def a3(*a, &b) = nope(*a, &b)
  def a4 = nope(t(3), &t(proc { 1 }))
  def a5 = nope(&t(5))
  def a6(*, **, &) = nope(*, **, &)
  def a7(...) = nope(...)
  def a8(&b) = [nope(&b), 1]
  def a9(&b)
    x = nope(&b)
    x
  end
  def self.s1(&b) = nope(&b)
  def a10(&b) = nope(&b) || 3
  def a11(&b) = puts(nope(&b))
  def a12(&b) = nope(&b).foo
  def a13(&b) = [1].each { nope(&b) }
end
def try(l)
  p [l, yield]
rescue NoMethodError, TypeError => e
  puts "#{l}: #{e.class}: #{e.message}"
end
b = B.new
try(:keyword) { b.a1 { 1 } }
try(:anonymous) { b.a2 { 1 } }
try(:"no block") { b.a2 }
try(:splat) { b.a3(1, 2) { 1 } }
try(:order) { b.a4 }
try(:"no proc") { b.a5 }
try(:"all anonymous") { b.a6(1, k: 1) { 1 } }
try(:forwarded) { b.a7(1) { 1 } }
try(:"in an array") { b.a8 { 1 } }
try(:assigned) { b.a9 { 1 } }
try(:"class method") { B.s1 { 1 } }
try(:or) { b.a10 { 1 } }
try(:puts) { b.a11 { 1 } }
try(:receiver) { b.a12 { 1 } }
try(:"in a block") { b.a13 { 1 } }
p $log.map { |x| x.is_a?(Proc) ? :proc : x }

module Mo
  def self.m(&b) = nope(&b)
  def inc(&b) = nope(4, &b)
end
class K
  include Mo
end
try(:module) { Mo.m { 1 } }
try(:included) { K.new.inc { 1 } }

pr = proc { 1 }
begin
  nope(2, &pr)
rescue NoMethodError => e
  puts e.message
end

# a method defined later takes the call
class V
  def go(&b) = later(1, &b)
end
v = V.new
begin
  v.go { 1 }
rescue NoMethodError => e
  p e.name, e.args, e.receiver.equal?(v)
end
class V
  def later(x) = yield(x + 10)
end
p v.go { |x| x }

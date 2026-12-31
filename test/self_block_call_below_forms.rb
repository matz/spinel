# Forms of the block and of the method that only a subclass defines: next, break, return, a passed block, a private
# method, keywords, method_missing, an exception class, define_method.
class B
  def method_missing(n, *a, &k) = n == :each ? k.call(:mm) : super
  def respond_to_missing?(n, p = false) = n == :each
  def go = each { |v| v }
end
class C < B
  def each; yield :own; end
end
p B.new.go, C.new.go
class P
  def sum
    t = 0
    n = walk { |v| next 0 if v == 2; t += v; v }
    [t, n]
  end
  def first_one = walk { |v| return v }
  def brk = walk { |v| break v * 10 if v > 1; v }
  def self_form = self.walk { |v| v.to_s }
  def pass(&b) = walk(&b)
  def nested = walk { |v| walk { |w| p [v, w] } }
end
class Q < P
  private def walk; yield 1; yield 2; yield 3; end
end
class R < P
  def walk(a = 5, k: 1); r = yield(a, k); r; end
end
q = Q.new
p q.sum, q.first_one, q.brk, q.self_form, q.pass { |v| v + 1 }
q.nested
r = R.new
p r.sum, r.first_one, r.brk, r.self_form, r.pass { |v, w| [v, w] }
begin; P.new.sum; rescue NoMethodError => e; puts e.message; p e.name, e.receiver.class; end
begin; P.new.self_form; rescue NoMethodError => e; puts e.message; end
begin; q.walk { }; rescue NoMethodError => e; puts e.message; end
class P3
  attr_reader :log
  def initialize; @log = []; end
  def run(x) = visit(x, k: 2) { |v| @log << v; note(v) }
  def note(v) = v
end
class Q3 < P3
  def visit(x, k:); yield x + k; end
end
class R3 < P3
  def visit(x, k: 0, **o); yield x * k; yield o; end
end
q = Q3.new; p q.run(3), q.log
r = R3.new; p r.run(3), r.log
class Er < StandardError
  def go = parts { |v| v.to_s }
end
class Er2 < Er
  def parts; yield message; end
end
begin; raise Er2, "boo"; rescue Er => e; p e.go; end
begin; Er.new("x").go; rescue NoMethodError => e; puts e.message; end
class V
  def initialize(a) = @a = a
  def go = parts { |v| v + 1 }
end
class V2 < V
  def parts; yield @a; end
end
p V2.new(4).go
class D
  define_method(:go) { parts { |v| v + 2 } }
end
class D2 < D
  def parts; yield 1; end
end
p D2.new.go
begin; D.new.go; rescue NoMethodError => e; puts e.message; end
class Q5; def go(x) = x || map { |s| s + 1 }; end
p Q5.new.go(1)
begin; Q5.new.go(nil); rescue NoMethodError => e; puts e.message; end

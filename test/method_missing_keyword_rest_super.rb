# A method_missing that takes keywords (a named **k, named keywords) and calls super, bare or with the keywords
# written: the hook answers its names, and the NoMethodError for the others carries the keywords as the args
# list's last Hash.
def t(l)
  v = yield
  puts "#{l} #{v.inspect}"
rescue NoMethodError => e
  puts "#{l} #{e.class} #{e.message} #{e.args.inspect} #{e.name.inspect}"
end
class A
  def method_missing(n, *a, **k, &b) = n.to_s.start_with?("g") ? [n, a, k, b ? b.call : nil] : super
  def respond_to_missing?(n, p = false) = n.to_s.start_with?("g") || super
end
class B
  def method_missing(n, *a, **k) = n == :hi ? k.size : super(n, *a, **k)
end
class C
  def method_missing(n, *a, **k) = n == :hi ? 1 : super(n, *a, z: 9)
end
class D
  def method_missing(n, x = 1, **k) = n == :hi ? [x, k] : super
end
class E
  def method_missing(n, *a, **) = n == :hi ? 2 : super
end
class G
  def method_missing(n, *a, **k)
    k = { w: 1 } if n == :wk
    n == :hi ? 3 : super
  end
  private def sec = 1
end
class H < A
end
class N
  def method_missing(n, *a, y: 1, **k) = n == :hi ? [a, y, k] : super
end
class N2
  def method_missing(n, y:) = n == :hi ? y : super
end
t("A g") { A.new.go(1, q: 2) { 5 } }
t("A g0") { A.new.go }
t("A f") { A.new.foo(1, q: 2) }
t("A fb") { A.new.foo { 1 } }
t("A r") { A.new.respond_to?(:gx) }
t("A put") { A.new.putc(65) }
t("A fmt") { A.new.format("%d", 1) }
t("A ps") { A.new.public_send(:format, "%d", 1) }
t("A s") { A.new.send(:gq, 1) }
t("H g") { H.new.go(2) }
t("H f") { H.new.foo(x: 1) }
t("B hi") { B.new.hi(a: 1, b: 2) }
t("B f") { B.new.foo(1, a: 1) }
t("B f0") { B.new.foo }
t("C f") { C.new.foo(1) }
t("C hi") { C.new.hi }
t("D hi") { D.new.hi(4, e: 1) }
t("D f") { D.new.foo(e: 1) }
t("D f2") { D.new.foo }
t("E hi") { E.new.hi(r: 1) }
t("E f") { E.new.foo(r: 1) }
t("G wk") { G.new.wk(1) }
t("G sec") { G.new.sec }
t("G f") { G.new.foo(k: 1) }
o = ARGV.empty? ? A.new : nil
t("nil g") { o.go(1) }
t("two") { [A.new.foo(1), B.new.hi(c: 1)] rescue $!.message }
def tail(o) = o.foo(k: 1)
t("tail") { tail(A.new) }
x = ARGV.empty? ? B.new : A.new
t("box") { x.foo(1, a: 2) }
t("N hi") { N.new.hi(1, y: 2, z: 3) }
t("N f") { N.new.foo(1, z: 3) }
t("N f0") { N.new.foo }
t("N fmt") { N.new.format("%d", 1) }
t("N2 hi") { N2.new.hi(y: 5) }
t("N2 f") { N2.new.foo(y: 6) }

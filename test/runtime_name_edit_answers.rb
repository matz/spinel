# spinel: gc-stress
# undef_method(name) and remove_method(name) in a class method with a name the
# run gives answer the class, and private(name), public(name) and
# protected(name) their argument, as CRuby's do.
class C
  def a; end; def b; end; def c; end; def d; end; def e; end; def f; end
  def self.u(n) = undef_method(n)
  def self.pv(n) = private(n)
  def self.pb(n) = public(n)
  def self.pt(n) = protected(n)
  def self.u2(n, m)
    k = undef_method(n, m)
    k
  end
  def self.quiet(n)
    private(n)
    :done
  end
end
class D < C
  def a; end; def c; end
end
class R
  def b; end; def g; end
  def self.r(n) = remove_method(n)
  def self.r2(n)
    k = remove_method(n)
    [k, k == R]
  end
end
ns = [:a, :b, :c, "d", :e, :f, :g]
p C.u(ns[0])
p R.r(ns[1])
p R.r2(ns[6])
p C.pv(ns[2])
p C.pb(ns[2])
p C.pt(ns[3])
x = C.pv(ns[2])
p x.equal?(ns[2]), x
p D.u(ns[0]), D.pv(ns[2])
p C.u2(ns[4], ns[5])
p C.quiet(ns[2])
k = D.u(ns[2])
p k == D, k.name
p C.instance_methods(false).sort, C.private_instance_methods(false)
begin
  C.u(ns[0])
rescue NameError => e
  puts e.message
end

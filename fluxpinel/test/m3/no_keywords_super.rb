# a bare super passes the keywords that ruby2_keywords kept, and **nil refuses only real ones
def t(l)
  puts "#{l}: #{yield.inspect}"
rescue ArgumentError => e
  puts "#{l}: ArgumentError #{e.message}"
end
class A
  def n(x, **nil) = x
  def o(x = :none, **nil) = x
  def k(x = :none, **kw) = [x, kw]
  def b(x, **nil) = [x, yield]
end
class B < A
  ruby2_keywords def n(*a) = super
  ruby2_keywords def o(*a) = super
  ruby2_keywords def k(*a) = super
  ruby2_keywords def b(*a) = super { 1 }
end
class C < A
  ruby2_keywords def n(*a) = super(*a)
  def k(*a) = super
  def n2(*a, **k) = method(:n).unbind.bind_call(self, *a, **k)
end
class D < A
  def n(x, **k) = super
  def o(*a, **k) = super
end
t(1) { B.new.n(a: 1) }
t(2) { B.new.n({ a: 1 }) }
t(3) { B.new.o(a: 1) }
t(4) { B.new.k(a: 1) }
t(5) { B.new.k({ a: 1 }) }
t(6) { B.new.b(a: 1) }
t(7) { C.new.n(a: 1) }
t(8) { C.new.k(a: 1) }
t(9) { D.new.n(1, a: 1) }
t(10) { D.new.o(a: 1) }
t(11) { D.new.o }
t(12) { D.new.n(1) }
t(13) { A.new.n(1, a: 1) }
t(14) { A.new.n(a: 1) }
class E < A
  ruby2_keywords def n(*a)
    a = a.dup
    super
  end
  ruby2_keywords def o(*a)
    a << 1 if false
    super(*a) { }
  end
end
t(15) { E.new.n(a: 1) }
t(16) { E.new.o(a: 1) }
# the same from threads that wait in between
class At
  def n(x, **nil) = x
  def y = yield({ a: 1 })
end
class Bt < At
  ruby2_keywords def n(*a) = super
  ruby2_keywords def m(*a) = send(:m2, *a)
  def m2(x, **nil) = x
  def kw(**k) = k
end
bad = Hash.new(0)
ts = 6.times.map do |i|
  Thread.new do
    b = Bt.new
    400.times do |j|
      begin
        bad[:n] += 1 unless b.n(a: j) == { a: j }
        bad[:m] += 1 unless b.m(a: j) == { a: j }
        bad[:kw] += 1 unless b.kw(z: j) == { z: j }
        begin
          b.m2(1, q: 1)
          bad[:refuse] += 1
        rescue ArgumentError
        end
      rescue ArgumentError => e
        bad[e.message] += 1
      end
      Thread.pass if j % 7 == 0
    end
  end
end
ts.each(&:join)
p bad
# the kept keywords on the way to method_missing
class Xm
  def method_missing(name, x = :none, **nil) = [name, x]
  def respond_to_missing?(*) = true
  ruby2_keywords def no_such(*a) = super
  ruby2_keywords def no_such2(*a) = super(*a)
  ruby2_keywords def no_such3(*a) = nothing(*a)
  ruby2_keywords def no_such4(*a) = send(:nothing2, *a)
  def real(**k) = super
end
t(31) { Xm.new.no_such(a: 1) }
t(32) { Xm.new.no_such2(a: 1) }
t(33) { Xm.new.no_such3(a: 1) }
t(34) { Xm.new.no_such4(a: 1) }
t(35) { Xm.new.real(a: 1) }
t(36) { Xm.new.nothing3(a: 1) }
t(37) { Xm.new.no_such({ a: 1 }) }

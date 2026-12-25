# A private def under a run-time condition: a class below the def's that makes
# the name public answers it, and a receiver whose class only the run tells
# (one element of a mixed Array) raises for the private method ahead of any
# argument count, or "undefined" where the def has not run.
def try
  yield
rescue ArgumentError, NoMethodError => e
  "#{e.class}: #{e.message}"
end

# a subclass, an includer and a class side that open the name
class A
  if ARGV.empty?
    private def m(a) = "m#{a}"
  end
end
class B < A; public :m; end
puts B.new.m(1), try { A.new.m(1) }
puts [B.new, 3][0].m(2)

module M
  if ARGV.empty?
    private def q(a) = "q#{a}"
  end
end
class C; include M; public :q; end
class C2; include M; end
puts C.new.q(1), try { C2.new.q(1) }

class K
  class << self
    if ARGV.empty?
      private def s(a) = "s#{a}"
    end
  end
end
class L < K; public_class_method :s; end
puts L.s(1), try { K.s(1) }

# the call that can only raise, read as the value the subclass's answers
def held(o)
  r = begin
    o.m(1)
  rescue NameError
    $!.message
  end
  r
end
puts held(A.new)

# ran, and not run, at every count
class D
  if ARGV.empty?
    private def baz = 2
  end
end
class E < D; end
class F
  if ARGV.size > 3
    private def baz = 2
  end
end
[D.new, E.new, F.new].each do |o|
  puts try { o.baz }, try { o.baz(1) }, try { o.public_send(:baz) }, try { o.public_send(:baz, 1) }
end

# beside another class's method of the name
class G
  def foo(a) = a
end
class H
  if ARGV.empty?
    private def foo(x) = x
  end
end
class I
  if ARGV.size > 3
    private def foo(x) = x
  end
end
[H.new, G.new, I.new].each do |o|
  puts try { o.foo }, try { o.foo(1) }, try { o.foo(1, 2) }, try { o.public_send(:foo) }
end

# behind the conditional def, a superclass's private method of the name
class J
  private def low(x) = 0
end
class N < J
  if ARGV.size > 3
    private def low(x) = 2
  end
end
[N.new, J.new, 3].each do |o|
  puts try { o.low }, try { o.low(1, 2) }, try { o.low(1) }, try { o.public_send(:low) }
end

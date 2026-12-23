# f[*args] spreads any number of arguments where f is a Method or a Proc, typed
# or known only at run time
def rest(*a) = a
def two(a, b = 9) = [a, b]
m = method(:rest)
o = method(:two)
a = [1, 2, 3].select { |x| x > 0 }
p m[*a]
p m[0, *a]
p m[*a, 4]
p m[*a.first(2)]
p m[*a.map { |x| x + 1 }]
p o[*a.first(2)], o[*a.first(1)]
begin; o[*a]; rescue ArgumentError => e; p e.message; end
l = ->(*x) { x }
p l[*a], l[0, *a], l[*a.map { |x| x * 2 }]
s = ->(x, y) { x + y }
p s[*a.first(2)]
begin; s[*a]; rescue ArgumentError => e; p e.message; end
class A
  def im(*a) = a
  def self.cm(*a) = a
end
i = A.new.method(:im)
p i[*a]
k = A.method(:cm)
p k[*a, 4]
q = m.to_proc
p q[*a], q[0, *a]
p "hello"[*a.first(2)], a[*a.first(2)]

def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
def go(f, x) = f[*x]
def go1(f, x) = f[0, *x]
def go2(f, x) = f[*x, :z]
m = method(:rest)
l = ->(*x) { x }
a = [1, 2, 3].select { |x| x > 0 }
t(:m) { go(m, a) }
t(:l) { go(l, a) }
t(:pre) { go1(m, a) }
t(:post) { go2(l, a) }
t(:none) { go(m, []) }
t(:one) { go(l, [5]) }
t(:arity) { go(method(:two), a) }
t(:lam) { go(->(x) { x }, a) }

o = [a.first, a.first]
[method(:rest), ->(*x) { x.sum }, [7, 8, 9], "hello", {1 => 2}].each_with_index do |f, i|
  t(i) { f[*a] }
  t(i) { f[*o] }
  t(i) { f[*a.first(1)] }
end

class A; def length = 3; end
class B; def length = 2.5; end
class C; def length = "three"; end
class D; def length = :sym; end
class E; def length = nil; end
x = [A.new, "abcd", [1], {a: 1}][ARGV.size]
b = B.allocate
c = Marshal.load(Marshal.dump(C.allocate))
d = D.instance_method(:length).bind(D.allocate).call rescue 0
arr = [x, b, c]
arr.each { |o| p o.length }
e = Object.const_get(:E).allocate
p e.length
objs = [A.new, b, c, e, D.allocate]
p objs.map { |o| o.length }

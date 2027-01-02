# A call made before any method_missing of the receiver's chain exists finds none, also where both the class and a class
# above it get one later; and one undefined leaves the error that names the call, not method_missing.
class A; end
class B < A; end
class C < B; end

def go
  [A, B, C].each do |k|
    p((k.new.foo(1) rescue $!.message), (k.new.zip { 3 } rescue $!.message))
  end
  p((C.new.zip(1) rescue $!.message), (A.new.size rescue $!.message))
end
go

class A
  def method_missing(n, *a) = [:a, n, a]
end
go

class C
  def method_missing(n, *a, &b) = n == :zip ? super : [:c, n, a]
end
go

class B
  def method_missing(n, *a, &b) = b ? [:b, n, b.call] : super
end
go

class A
  undef method_missing
end
go
begin
  B.new.foo(1)
rescue NoMethodError => e
  p e.name, e.receiver.class
end

# the nearest one first, the one above it later
class P; end
class Q < P; end
def ask = p((Q.new.bar rescue $!.class), (P.new.bar rescue $!.class))
ask
class Q
  def method_missing(n, *a) = n == :bar ? super : [:q, n]
end
ask
class P
  def method_missing(n, *a) = [:p, n]
end
ask

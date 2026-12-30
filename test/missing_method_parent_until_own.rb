# a superclass's method_missing answers until the class's own is defined, and again after it is removed
class A
  def method_missing(n, *a) = [:a, n, a]
end
class B < A
end
def go = [A, B].each { |k| p((k.new.foo(1) rescue $!.message)) }
go
class B
  def method_missing(n, *a, &b) = n == :foo ? [:b, n] : super
end
go
class C < A
  def self.make = new
end
def cgo(x) = p((x.zed rescue $!.message), x.respond_to?(:zed))
cgo(C.make)
module M
  def method_missing(n, *a) = [:m, n, super]
end
class C; include M; end
cgo(C.make)
class C
  def method_missing(n, *a) = [:c, n, super]
end
cgo(C.make)
class D < A
  prepend(Module.new { def zork = 1 })
  def zed = 5
end
cgo(D.new)
class D; undef zed; end
cgo(D.new)
class D
  def method_missing(n, *a) = [:d, n]
end
cgo(D.new)

# with an undef between
class Base
  def foo = 1
  def method_missing(n, *a) = [:par, n]
end
class Sub < Base; end
def go2(v) = p((v.foo rescue $!.message))
go2(Sub.new)
class Sub; undef foo; end
go2(Sub.new)
class Sub
  def method_missing(n, *a) = [:a, n]
end
go2(Sub.new)
class Sub; remove_method :method_missing; end
go2(Sub.new)

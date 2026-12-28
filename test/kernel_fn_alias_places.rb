# Where the alias stands: a subclass, a reopened class, `class << self`, a module, alias_method, an unrelated class
class A0
  alias old puts
  def puts(*a) = old("A", *a)
end
class B0 < A0
  def go = (old("b"); puts("c"))
  def old(*a) = super("sub", *a)
end
B0.new.go
class C0 < A0
  def go = old("plain")
  public :old
end
C0.new.go
C0.new.old("pub")
class B1
  alias old puts
end
class B1
  def puts(*a) = old("own", *a)
end
B1.new.instance_eval { puts 1 }
x = B1.new
x.puts 3
class B2
  alias_method :old, :puts
  define_method(:puts) { |*a| old("own", *a) }
  def go = puts("d")
end
B2.new.go
class E2
  private
  alias_method :old, :print
  public
  def print(*a) = old("own", *a, "\n")
end
E2.new.print 4
class B3
  class << self
    alias old puts
    def puts(*a) = old("own", *a)
  end
  def self.go = puts("q")
end
B3.go
module M4
  alias old puts
  def puts(*a) = old("own", *a)
end
class Q4
  include M4
  def go = puts("q")
end
Q4.new.go
class A5
  def puts(*a) = print("A", *a, "\n")
end
class B5
  alias old puts
  def go = old("q")
end
B5.new.go
A5.new.puts 1
class A6
  def puts(*a) = print("A", *a, "\n")
end
class B6 < A6
  alias old puts
  def puts(*a) = old("own", *a)
  def go = puts("q")
end
B6.new.go
module M7
  def puts(*a) = print("M", *a, "\n")
end
class B7
  include M7
  alias old puts
  def puts(*a) = old("own", *a)
  def go = puts("q")
end
B7.new.go
module N8
  def puts(*a) = print("N", *a, "\n")
end
class B8
  prepend N8
  alias old puts
  def puts(*a) = old("own", *a)
  def go = puts("q")
end
B8.new.go
class B9
  alias old Integer
  def Integer(x, **k) = old(x, **k) || -1
  def go = p(Integer("12"), Integer("z", exception: false))
end
B9.new.go
class Meta
  alias old puts
  def puts(*a) = old("own", *a)
  def go = p(method(:old).arity, method(:old).name, method(:old).owner)
  alias ow warn
  def warn(x) = ow(x, uplevel: 0)
  def w = warn("m")
end
Meta.new.go
p Meta.private_instance_methods(false).sort, Meta.new.respond_to?(:old), Meta.new.respond_to?(:old, true)
begin
  Meta.new.old
rescue NoMethodError => e
  puts e.message
end
Meta.new.send(:old, 5)

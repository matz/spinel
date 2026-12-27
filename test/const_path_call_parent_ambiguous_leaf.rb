# `token_class::Type`, a constant path through a value that is no local or
# self, where classes in several scopes are named Type: the value is read
# once and the constant is looked up in the class or module it is.
module M
  class A
    class Type; def hi = :a; end
  end
  class B
    class Type; def hi = :b; end
  end
  class None; end
end
class Type; def hi = :top; end
class Kid < M::A; end
module W
  module In
    class Type; end
  end
end

class Foo
  def self.token_class = M.const_get("A")
  def self.construct_defaults
    { type: token_class::Type }
  end
end
puts Foo.construct_defaults[:type]

def tr(x)
  puts "read"
  x
end

p tr(M::A)::Type, tr(M::B)::Type.new.hi
p tr(Kid)::Type, tr(Object)::Type
p tr(W)::In::Type
p tr(M)::A::Type
p [M::A, M::B].map { |k| tr(k)::Type.new.hi }
p [M::A, M::B].map { |k| [k][0]::Type }
none = nil
p (none || M::B)::Type
@held = M::B
p @held::Type

# no module, and a module without the constant
begin
  tr(5)::Type
rescue TypeError => e
  puts e.message
end
begin
  tr(nil)::Type
rescue TypeError => e
  puts e.message
end
begin
  tr(M::None)::Type
rescue NameError => e
  puts e.message
end

# a parameter's default, a condition, a when
def opt(a, k = tr(a)::Type, *rest, z: tr(M::B)::Type) = [a, k, rest, z]
p opt(M::A)
p opt(M::A, 1, z: 2)
class Holder
  def initialize(k = tr(M::A)::Type) = @k = k
  attr_reader :k
end
p Holder.new.k, Holder.new(4).k
i = 0
while tr(M::A)::Type && i < 2
  i += 1
end
p i
case M::A::Type.new
when tr(M::B)::Type then puts "b"
when tr(M::A)::Type then puts "a"
end
def rec(n) = n == 0 ? M::A : (rec(n - 1)::Type.new.hi == :a ? M::B : M::A)
p rec(3)::Type

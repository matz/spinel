# A class's own `def self.method` answers for that class alone: a class value beside it is asked for the builtin's
# Method, `super` in one reaches the parent's or the builtin's, and public_method is the builtin's.
class Route0
  def self.method(name)
    return "own" if name == :zz
    super
  end
  def self.hi(x) = x + 1
end
p Route0.method(:zz)
p Route0.method(:hi).call(3)

class A1
  def self.method(n) = "A#{n}"
end
class B1 < A1
end
class C1
  def self.hey(x) = x * 2
end
[A1, B1, C1].each { |k| m = k.method(:hey); p(m.is_a?(String) ? m : m.call(4)) }
k = [C1, A1][0]
p k.method(:hey).call(5)
[A1, 3, C1].each { |k| m = k.method(:to_s); p m.class }

class A2
  def self.method(n) = [:a, n]
end
class B2 < A2
  def self.method(n) = super
end
class C2
  def self.hey(x) = x * 2
end
[A2, B2].each { |k| p k.method(:hey) }
[B2, C2].each { |k| p k.method(:hey).class }

class A3
  def method(n) = [:a, n]
end
class B3 < A3
  def method(n) = super
end
class C3
  def hey(x) = x * 2
end
[B3.new, C3.new].each { |k| m = k.method(:hey); p(m.is_a?(Method) ? m.call(4) : m) }

module M4
  def self.method(n) = "M#{n}"
  def self.hey(x) = x
end
class A4
  class << self
    def method(n, *r) = [:a, n, r]
  end
  def hey(x) = x + 100
end
class B4 < A4
  def self.method(n) = [:b, super]
end
class C4
  def self.hey(x) = x * 2
  def method(n) = "ci#{n}"
end
class D4
  def hey(x) = x * 3
end
def show4(m, x) = p(m.is_a?(Method) ? m.call(x) : m)
[M4, A4, B4, C4, C4.new, D4.new, A4.new].each { |k| show4(k.method(:hey), 4) }
def g4(k) = k.method(:hey)
show4(g4(M4), 1)
show4(g4(C4), 1)
show4(g4(D4.new), 1)
i = 0
arr = [C4, A4]
show4(arr[(i += 1) - 1].method(:hey), 2)
p i
@k = arr[1]
show4(@k.method(:hey), 2)

class A5
  def self.method(n) = "A#{n}"
end
class C5
  def self.hey(x) = x * 5
  def self.foo(x) = x * 6
end
[A5, C5].each { |k| [:hey, :foo].each { |n| m = k.method(n); p(m.is_a?(Method) ? m.call(2) : m) } }
[A5, C5].each { |k| m = k.public_send(:method, :hey); p(m.is_a?(Method) ? m.call(2) : m) }
[A5, nil, C5].each { |k| m = k&.method(:hey); p(m.is_a?(Method) ? m.call(2) : m) }
[A5, C5].each { |k| m = k.public_method(:hey) rescue m = :none; p(m.is_a?(Method) ? m.call(2) : m) }
[A5, C5].each { |k| p k.method(:hey).to_s[0, 3] }

module M6
  def method(n) = [:m, n]
end
module N6
  def method(n) = super
end
class A6
  include M6
  def method(n) = [:a, super]
end
class B6
  extend M6
  def self.method(n) = [:b, super]
  def self.hey = 1
end
class C6
  include N6
  def hey = 2
end
class D6 < B6
  class << self
    def method(n) = [:d, super]
  end
end
p A6.new.method(:hey), B6.method(:hey), D6.method(:hey)

class A7
  def self.method(n) = "A#{n}"
end
class C7
  def self.hey(x) = x * 5
end
[A7, nil, C7].each { |k| m = k&.method(:hey); p(m.is_a?(Method) ? m.call(2) : m) }

class A8
  def method(n) = "A#{n}"
  def hoy = 7
end
p A8.new.public_method(:hoy).call
p A8.new.public_method(:method).call(:u)
[A8.new, 3].each { |o| p((o.public_method(:hoy).call rescue :no)) }

class A9
  def self.method(n) = "A#{n}"
end
class C9
  def self.hey(x) = x * 5
end
[A9, C9].each { |k| p((k.public_method(:hey).call(2) rescue $!.message)) }

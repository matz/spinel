# A class's own def self.undef_method or self.remove_method runs for a call in the class's body or a subclass's, and its
# super is Module's: what it names is taken away there. A class beside it that defines none is as it was.
class K1
  def a = 1
  def b = 2
  def self.undef_method(*n)
    puts "k #{n}"
    super
  end
  undef_method :a, :b
end
class Z1
  def a = 1
  def b = 2
  def c = 3
  undef_method :a
  undef_method :b, "c"
end
p((K1.new.a rescue $!.message), (K1.new.b rescue $!.message), (Z1.new.a rescue $!.message), (Z1.new.c rescue $!.message))
class Y1 < Z1
  def self.method_undefined(n) = puts("u #{n}")
  def q = 1
  undef_method :q
end
class K2
  def a = 1
  def b = 2
  def self.undef_method(n)
    puts "k #{n}"
    super(:b)
  end
  undef_method :a
end
class L2 < K2
  def b = 3
  def c = 1
  undef_method :c
end
p K2.new.a, (K2.new.b rescue $!.message), (L2.new.b rescue $!.message), L2.new.c, L2.new.a
class K3
  def a = 1
  class << self
    def undef_method(n) = super
  end
  p K3.new.a
  undef_method :a
  p((K3.new.a rescue $!.message))
end
class Q3
  def a = 1
end
Q3.class_eval do
  undef a
end
p((Q3.new.a rescue $!.message))
class K4
  def a = 1
  def b = 2
  def self.remove_method(*n)
    puts "k #{n}"
    super
  end
  remove_method :a, :b
end
class Z4
  def a = 1
  def b = 2
  def c = 3
  remove_method :a
  remove_method :b, "c"
end
p((K4.new.a rescue $!.message), (K4.new.b rescue $!.message), (Z4.new.a rescue $!.message), (Z4.new.c rescue $!.message))
class Y4 < Z4
  def self.method_removed(n) = puts("u #{n}")
  def q = 1
  remove_method :q
end
class K5
  def a = 1
  def b = 2
  def self.remove_method(n)
    puts "k #{n}"
    super(:b)
  end
  remove_method :a
end
class L5 < K5
  def b = 3
  def c = 1
  remove_method :c
end
p K5.new.a, (K5.new.b rescue $!.message), (L5.new.b rescue $!.message), L5.new.c, L5.new.a
module T6
  def remove_method(n)
    puts "t"
    super
  end
end
class K6
  extend T6
  def a = 1
  remove_method :a
end
p((K6.new.a rescue $!.message))
class N7
  def a = 1
  def self.undef_method(*n) = :none
  def self.remove_method(*n) = :none
  undef_method :a
  remove_method :a
end
p N7.new.a
class K8; def a = 1; def b = 2; undef_method :a if K8; end
p((K8.new.a rescue $!.message))
class K8; def self.undef_method(*) = puts("um"); undef_method :b; end
p K8.new.b

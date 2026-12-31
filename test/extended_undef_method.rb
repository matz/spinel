# A module's undef_method, which a class that extends it runs for the undef_method calls of its body.
module T1
  def undef_method(n)
    puts "t"
    super
  end
end
class K1
  extend T1
  def a = 1
  undef_method :a
end
p((K1.new.a rescue $!.message))
module T2
  def undef_method(n)
    puts "t #{n}"
    super
  end
end
class Before2
  def a = 1
  def b = 2
  undef_method :a
end
class K2
  def a = 1
  def b = 2
  undef_method :b
  extend T2
  undef_method :a
end
class Sub2 < K2
  def c = 3
  undef_method :c
end
class Inc2
  include T2
  def a = 1
  undef_method :a
end
class S2
  class << self
    include T2
  end
  def a = 1
  undef_method "a"
end
def try(o, m) = (o.send(m) rescue $!.message.sub(/0x\h+/, ""))
p try(Before2.new, :a), try(Before2.new, :b), try(K2.new, :a), try(K2.new, :b), try(Sub2.new, :c), try(Inc2.new, :a), try(S2.new, :a)
module Log3
  def undef_method(*names)
    (@log ||= []).concat(names)
    super(*names)
  end
  def log = @log
end
class K3
  extend Log3
  def a = 1
  def b = 2
  def c = 3
  undef_method :a, :b
end
p K3.log, K3.instance_methods(false)
p((K3.new.a rescue $!.class), K3.new.c)
module Quiet3
  def undef_method(n) = puts("quiet #{n}")
end
class Q3
  extend Quiet3
  def a = 1
  undef_method :a
end
p Q3.new.a

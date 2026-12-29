# calls in a method of Object's that a class's hook must not take
class Object
  def there = "there"
  def a = there
  def b = to_s.class
  def c = format("%d", 3)
  def d = defined?(zzz).inspect
  def e = respond_to?(:zzz)
  def f = Other.new.instance_eval { zzz }
  def g = x = 5
  def h = self&.there
end
class Other
  def zzz = "Other#zzz"
end
class K
  def self.method_missing(n, *a) = "K #{n}"
end
p K.a, K.b, K.c, K.d, K.e, K.f, K.g, K.h
class Object
  def early = yyy
end
class Late; end
begin
  Late.early
rescue NameError => e
  puts e.message
end
class Late
  def self.method_missing(n, *a) = "Late #{n}"
end
class Object
  def opt(x = www) = x
  def idx = self[2]
  def op = self + 1
  def chain = zzz.size
  def cond = (zzz ? 1 : 2)
end
p K.opt, K.chain, K.cond
class Half
  if ARGV.size > 5
    def self.method_missing(n, *a) = "Half #{n}"
  end
end
begin
  Half.early
rescue NameError => e
  puts e.message
end

require_relative "intconv"
class Index
  def to_int = 7
end
class Wrong
  def to_int = "x"
end
class OneArgument
  def respond_to?(name) = name == :to_int
  def to_int = 17
end
class Denied
  def respond_to?(name) = false
  def to_int = 17
end
class Broken
  def respond_to?(name) = raise(ArgumentError, "inside")
  def to_int = 17
end
class Hidden
  private def to_int = 21
end
class Bare < BasicObject
  def to_int = 19
end
class BareDenied < BasicObject
  def respond_to?(name) = false
  def to_int = 19
end
class BareNone < BasicObject
end
class Relayed < BasicObject
  def respond_to?(*args) = one(*args)
  def one(name) = true
  def to_int = 23
end
class NoMethodObject
  def method(name) = raise(NotImplementedError, "method")
  def to_int = 25
end
class Claims
  def respond_to?(name, all = false) = true
end
class Answers
  def respond_to?(name) = name == :to_int
  def method_missing(name, *args) = name == :to_int ? 31 : super
end
class Promises
  def respond_to_missing?(name, all) = true
end
class Asked
  def respond_to_missing?(name, all) = raise(ArgumentError, "asked for #{name}")
end
SINGLE = BareNone.new
def SINGLE.to_int = 27
[5, 2.9, -1e30, 18_446_744_073_709_551_616, Rational(7, 2), Complex(3, 0), Index.new, Wrong.new, OneArgument.new, Denied.new, Hidden.new, Bare.new,
 BareDenied.new, BareNone.new, NoMethodObject.new, Answers.new, Promises.new, Claims.new, SINGLE, nil, true, "5", []].each do |v|
  p IntConv.check(v)
  begin
    p IntConv.convert(v)
  rescue TypeError => e
    p e.message
  end
end
begin
  IntConv.check(Broken.new)
rescue ArgumentError => e
  p e.message
end
begin
  IntConv.check(Relayed.new)
rescue ArgumentError => e
  p e.message
end
begin
  IntConv.check(Asked.new)
rescue ArgumentError => e
  p e.message
end
p IntConv.check(Rational(18_446_744_073_709_551_616, 1))
begin
  IntConv.convert(Float::INFINITY)
rescue FloatDomainError => e
  p e.message
end

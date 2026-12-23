class H; def to_int = 5; end
class B; def to_int = "x"; end
class N; def to_int = nil; end
p Integer.try_convert(3)
p Integer.try_convert(2**70)
p Integer.try_convert(3.7)
p Integer.try_convert("1")
p Integer.try_convert(nil)
p Integer.try_convert(ENV)
p Integer.try_convert(H.new)
p Integer.try_convert(N.new)
begin; Integer.try_convert(B.new); rescue TypeError => e; puts e.message; end
begin; Integer.try_convert; rescue ArgumentError => e; puts e.message; end
begin; Integer.try_convert(1, 2); rescue ArgumentError => e; puts e.message; end
p Integer.respond_to?(:try_convert)
p Integer.try_convert(Rational(7, 2))
begin; Integer.try_convert(Float::NAN); rescue FloatDomainError => e; puts e.message; end

class Missing
  def method_missing(name, *args) = name == :to_int ? 9 : super
  def respond_to_missing?(name, include_all = false) = name == :to_int
end
p Integer.try_convert(Missing.new)

class Private
  private def to_int = 4
end
p Integer.try_convert(Private.new)
p Integer.try_convert(:sym)
p Integer.try_convert([1])
p Integer.try_convert(Complex(1, 0))
begin; Integer.try_convert(Complex(1, 2)); rescue RangeError => e; puts e.message; end

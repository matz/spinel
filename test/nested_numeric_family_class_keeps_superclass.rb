module M
  class Float < Numeric
    def to_f; 3.0; end
  end
  class Integer < Numeric
    def to_f; 4.0; end
  end
end
p M::Float.new.is_a?(Numeric)
p M::Float.superclass
p Math.sqrt(M::Float.new)
p Math.sqrt(M::Integer.new)
module MathSpecs
  class Float < Numeric
    def initialize(value=1.0)
      @value = value
    end
    def to_f
      @value
    end
  end
end
class D < Numeric
  def to_f; 2.0; end
end
p Math.sqrt(D.new)
p Math.acos(MathSpecs::Float.new(0.5)).round(12)
p Math.atan2(MathSpecs::Float.new, MathSpecs::Float.new)
p Math.ldexp(MathSpecs::Float.new, 2)
p Math.frexp(MathSpecs::Float.new)
p Math.log(MathSpecs::Float.new)
p Math.log(MathSpecs::Float.new, MathSpecs::Float.new(2.0))
begin; Math.sqrt("x"); rescue TypeError => e; p e.message; end
module N
  class Rational < Numeric
    def to_f = 0.25
  end
end
p N::Rational.ancestors.include?(Numeric)
p Math.sqrt(N::Rational.new)

# spinel: share
# Conditional `!=` fallback (`!(self == other)`) against a boxed argument across
# concrete non-boolean return types from `==`, before and after `def !=` runs.
Pt = Struct.new(:x, :y)

class RetObj
  def initialize(ok) = (@ok = ok)
  def ==(other) = (@ok ? self : nil)
end

class RetInt
  def initialize(v) = (@v = v)
  def ==(other) = @v
end

class RetFloat
  def ==(other) = 0.0
end

class RetStr
  def initialize(ok) = (@ok = ok)
  def ==(other) = (@ok ? "" : nil)
end

class RetSym
  def ==(other) = :ok
end

class RetNil
  attr_reader :called
  def initialize = (@called = 0)
  def ==(other)
    @called += 1
    nil
  end
end

class RetOptInt
  def initialize(ok) = (@ok = ok)
  def ==(other) = (@ok ? 0 : nil)
end

class RetOptFloat
  def initialize(ok) = (@ok = ok)
  def ==(other) = (@ok ? 0.0 : nil)
end

class RetStruct
  def ==(other) = Pt.new(1, 2)
end

class RetArr
  def ==(other) = []
end

class RetRange
  def ==(other) = (1..3)
end

class RetComplex
  def ==(other) = Complex(1, 2)
end

class RetBool
  def initialize(ok) = (@ok = ok)
  def ==(other) = @ok
end

class RetPoly
  def initialize(v) = (@v = v)
  def ==(other) = @v
end

def check_cond(mixed)
  p(RetObj.new(true) != mixed[0])
  p(RetObj.new(false) != mixed[0])
  p(RetInt.new(0) != mixed[0])
  p(RetInt.new(42) != mixed[1])
  p(RetFloat.new != mixed[0])
  p(RetStr.new(true) != mixed[0])
  p(RetStr.new(false) != mixed[0])
  p(RetSym.new != mixed[0])
  rn = RetNil.new
  p(rn != mixed[0])
  p rn.called
  p(RetOptInt.new(true) != mixed[0])
  p(RetOptInt.new(false) != mixed[0])
  p(RetOptFloat.new(true) != mixed[0])
  p(RetOptFloat.new(false) != mixed[0])
  p(RetStruct.new != mixed[0])
  p(RetArr.new != mixed[0])
  p(RetRange.new != mixed[0])
  p(RetComplex.new != mixed[0])
  p(RetBool.new(true) != mixed[0])
  p(RetBool.new(false) != mixed[0])
  p(RetPoly.new(false) != mixed[0])
  p(RetPoly.new(nil) != mixed[0])
  p(RetPoly.new(0) != mixed[0])
end

mixed = [1, "x", nil]
check_cond(mixed)

if mixed.length > 0
  class RetObj;      def !=(other) = "custom_obj"; end
  class RetInt;      def !=(other) = "custom_int"; end
  class RetFloat;    def !=(other) = "custom_float"; end
  class RetStr;      def !=(other) = "custom_str"; end
  class RetSym;      def !=(other) = "custom_sym"; end
  class RetNil;      def !=(other) = "custom_nil"; end
  class RetOptInt;   def !=(other) = "custom_oint"; end
  class RetOptFloat; def !=(other) = "custom_ofloat"; end
  class RetStruct;   def !=(other) = "custom_struct"; end
  class RetArr;      def !=(other) = "custom_arr"; end
  class RetRange;    def !=(other) = "custom_range"; end
  class RetComplex;  def !=(other) = "custom_complex"; end
  class RetBool;     def !=(other) = "custom_bool"; end
  class RetPoly;     def !=(other) = "custom_poly"; end
end

check_cond(mixed)

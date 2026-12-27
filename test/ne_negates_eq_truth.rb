# spinel: share
# Synthesized `!=` negates the Ruby truthiness of the receiver's runtime `==`,
# including subclass overrides, boxed results, unboxed operands, extra/keyword/
# typed parameters on `==`, `super`, `remove_method :!=`, and `Method#call`.
mixed = [1, "x", nil]

# super != with non-boolean ==, plus subclass overriding ==
class SuperBase
  def ==(o) = 1
  def !=(o) = super
end
class SuperSub < SuperBase
  def ==(o) = nil
end
p(SuperBase.new != mixed[0])
p(SuperSub.new != mixed[0])

# Superclass self != x with subclass and mixin overriding boolean ==
class BoolBase
  def ==(o) = true
  def ne_self(x) = (self != x)
end
class BoolSub < BoolBase
  def ==(o) = false
end
module MixFalse
  def ==(o) = false
end
class BoolMix < BoolBase
  include MixFalse
end
p BoolBase.new.ne_self(mixed[0])
p BoolSub.new.ne_self(mixed[0])
p BoolMix.new.ne_self(mixed[0])

# Boolean == with subclass defining != (boxed result)
class BoxedResBase
  def ==(o) = (o == 1)
end
class BoxedResSub < BoxedResBase
  def !=(o) = true
end
p(BoxedResBase.new != mixed[0])
p(BoxedResSub.new != mixed[0])

# Unboxed operand with non-boolean == returning 0 or nil
class UnboxedZero
  def ==(o) = 0
  def !=(o) = super
end
class UnboxedNil
  def ==(o) = nil
  def !=(o) = super
end
p(UnboxedZero.new != 5)
p(UnboxedNil.new != 5)

# Optional, keyword, kwrest, and RBS-typed parameters on ==
class OptParamEq
  def ==(o, y = 5) = true
  def !=(o) = super
end
class KwParamEq
  def ==(o, k: 1) = true
  def !=(o) = super
end
class KwRestEq
  def ==(o, **kw) = true
  def !=(o) = super
end
class TypedParamEq
  # @rbs (Integer) -> bool
  def ==(o) = (o == 1)
  def !=(o) = super
end
p(OptParamEq.new != mixed[0])
p(KwParamEq.new != mixed[0])
p(KwRestEq.new != mixed[0])
p(TypedParamEq.new != mixed[0])

# remove_method :!=, Method#call, and same-object identity (a != a)
class RemovedNe
  def ==(o) = 42
  def !=(o) = "gone"
  remove_method :!=
end
class AlwaysFalse
  def ==(o) = false
  def !=(o) = super
end
p(RemovedNe.new != mixed[0])
p(RemovedNe.new != 5)
p(UnboxedZero.new.method(:!=).call(mixed[0]))
p(UnboxedZero.new.method(:!=).call(5))
af = AlwaysFalse.new
p(af != af)

# == with a typed parameter, which the run time's == table asks only for an
# operand of exactly that type
class TypedSelfEq
  # @rbs (TypedSelfEq) -> bool
  def ==(o) = true
  def ne_self(o) = (self != o)
end
class TypedSelfSub < TypedSelfEq
  # @rbs (TypedSelfEq) -> bool
  def ==(o) = false
end
class TypedTimeEq
  # @rbs (Time) -> Integer
  def ==(o) = 1
  def !=(o) = super
end
class TypedTimeZero
  attr_reader :hits
  def initialize = (@hits = 0)
  # @rbs (Time) -> Integer
  def ==(o)
    @hits += 1
    0
  end
  def !=(o) = super
end
class TypedTimeOpt
  def initialize(ok) = (@ok = ok)
  # @rbs (Time) -> Integer?
  def ==(o) = (@ok ? 0 : nil)
  def !=(o) = super
end
class TypedTimeNil
  attr_reader :hits
  def initialize = (@hits = 0)
  # @rbs (Time) -> nil
  def ==(o)
    @hits += 1
    nil
  end
  def !=(o) = super
end
p TypedSelfEq.new.ne_self(TypedSelfSub.new)
p TypedSelfSub.new.ne_self(TypedSelfEq.new)
p(TypedTimeEq.new != Time.at(0))
tz = TypedTimeZero.new
p(tz != Time.at(0))
p tz.hits
p(TypedTimeOpt.new(true) != Time.at(0))
p(TypedTimeOpt.new(false) != Time.at(0))
tn = TypedTimeNil.new
p(tn != Time.at(0))
p tn.hits

# A subclass's == given by an alias alone, and by a module alone
class AliasBase
  def ==(o) = true
  def ne_self(x) = (self != x)
end
class AliasSub < AliasBase
  def never(o) = false
  alias == never
end
class MixBase
  def ==(o) = true
  def ne_self(x) = (self != x)
end
class MixSub < MixBase
  include MixFalse
end
p AliasSub.new.ne_self(mixed[0])
p MixSub.new.ne_self(mixed[0])

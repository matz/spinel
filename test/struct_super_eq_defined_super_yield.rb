# spinel: share
# `defined?(super)` in a Struct or Data subclass's `==` keeps seeing the
# builtin method when Object#== yields (leaving ver_eq_nil_self unwrapped).

class Object
  def ==(o) = block_given? ? yield(o) : equal?(o)
end
class SP < Struct.new(:v); end
class SC < SP
  def ==(o) = defined?(super)
end
class DP < Data.define(:v); end
class DC < DP
  def ==(o) = defined?(super)
end
sc = SC.new(1)
dc = DC.new(v: 1)
p sc == sc, dc == dc
class SP
  def ==(o) = true
end
class DP
  def ==(o) = true
end
p sc == sc, dc == dc
class SP
  undef ==
end
class DP
  undef ==
end
p sc == sc, dc == dc

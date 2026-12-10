# An inherited-method alias for #to_hash (with defaults, returning a Hash or
# non-Hash) resolves on the receiver's class rather than def_class, and
# Comparable#clamp works even when the class has no #<=>.
class Base
  def as_int(x = 1) = x + 41
  def as_hash(x = 1) = { b: x }
end

class SubInt < Base
  alias to_hash as_int
end

class SubHash < Base
  alias to_hash as_hash
end

p(({ a: 1 }.merge!(SubInt.new) rescue $!.class))
p({ a: 1 }.merge!(SubHash.new))
p({ a: 1 }.merge(SubHash.new))

class BareCmp
  include Comparable
end
c = BareCmp.new
p c.clamp(nil, nil).equal?(c)
p (c.clamp(1, 2) rescue $!.class)

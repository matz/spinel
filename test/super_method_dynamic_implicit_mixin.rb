# The top-level include puts Math behind WithObject#sin. Spinel
# cannot construct that builtin parent, but nil is only correct for
# the BasicObject descendant, which has no Object tail.
include Math

class WithObject
  def sin = :own
end
class Bare < BasicObject
  def sin = :own
end

def report_missing_parent(klass)
  p klass if klass.instance_method(:sin).super_method.nil?
rescue NotImplementedError
  # Only the builtin parent can be unrepresentable.
  raise if klass == Bare
end

report_missing_parent(WithObject)
report_missing_parent(Bare)

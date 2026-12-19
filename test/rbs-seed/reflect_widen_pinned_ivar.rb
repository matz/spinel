# A program that names an ivar reflectively (`instance_variable_get(:@values)`)
# widened every String Array ivar of that name to the general Array, a seeded
# one too: the seed's own Array[String] parameter then contradicted the slot
# ("--rbs seed contradicted: @values is declared Array[untyped]"). A pinned
# ivar keeps its declared type.
class RwpSelector
  def initialize(values)
    @values = values
  end

  def values
    @values
  end
end

class RwpOther
  def initialize
    @values = 1
  end
end

puts RwpSelector.new(["x", "y"]).values.join(",")
puts RwpOther.new.instance_variable_get(:@values)

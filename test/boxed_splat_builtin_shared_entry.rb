# Two different scopes share the generic entry for String#center.
# Alternating arities must leave the other site's operands intact.
class Pad
  def center(*args) = args
end

def width(obj, *args) = obj.center(*args)
def fill(other, *values) = other.center(*values)

values = ["a", Pad.new]
p width(values[0], 3)
p fill(values[0], 5, "-")
p width(values[1], 4, "+")
p fill(values[0], 3)

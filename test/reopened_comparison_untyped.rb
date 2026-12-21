# The empty Array has no inferred element type. Holding its parenthesized
# value must preserve the Array for both nil and the reopened method.
class Float
  def ==(other)
    p other
    false
  end

  def !=(other)
    p other
    true
  end
end

def compare(v)
  p v.==(([]))
  p v.!=(([]))
end

p 1.0.==(1)
p 1.0.!=(1)
compare(nil)
compare(1.0)

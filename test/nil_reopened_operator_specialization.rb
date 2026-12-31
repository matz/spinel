# The operator can answer nil even though both operands are literals.
# The Integer clone must not swallow the nil arm of the type check.

class String
  def +(other)
    other.empty? ? nil : 9
  end
end

def probe(x)
  if x.is_a?(Integer)
    :integer
  else
    :other
  end
end

p probe(:symbol)
p probe("a" + "")
p probe("a" + "b")

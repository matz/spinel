# Hash() calls a to_hash reopened on Numeric, whose self is boxed
class Numeric
  def to_hash(d = 1) = { a: d }
end
class VNumeric < Numeric; end
p Hash(VNumeric.new)

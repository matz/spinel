# a Hash key's hash and eql? reopened on Numeric, whose self is boxed
class Numeric
  def hash(d = 1) = 5
  def eql?(o, d = 1) = true
end
class VNumeric < Numeric; end
p VNumeric.new.hash
p({ VNumeric.new => 1 }[VNumeric.new])

# An infinite Float's <=> asks an object's #infinite? that takes only optional parameters
class Inf
  def infinite?(x = 1) = x
  def coerce(o) = [o, 1.0]
end

class NegInf
  def infinite?(sign: -1) = sign
  def coerce(o) = [o, 1.0]
end

class Fin
  def infinite?(x = nil) = x
  def coerce(o) = [o, 1.0]
end

p Float::INFINITY <=> Inf.new
p(-Float::INFINITY <=> Inf.new)
p Float::INFINITY <=> NegInf.new
p(-Float::INFINITY <=> NegInf.new)
p Float::INFINITY <=> Fin.new
p 1.0 <=> Inf.new

# a default that reads the object
class Rd
  def initialize(s) = @s = s
  def infinite?(x = @s) = x
  def coerce(o) = [o, 1.0]
end
p Float::INFINITY <=> Rd.new(1)

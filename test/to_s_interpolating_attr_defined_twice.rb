# `def to_s = "v#{n}"` defined twice, n an attribute: with
# --int-overflow=promote n is held boxed, and the interpolation's own
# dispatch reaches V#to_s from inside V#to_s. The C build failed there
# (a forced inline of a function that calls itself).
class V
  attr_reader :n
  def initialize(n) = @n = n
  def to_s = "v#{n}"
end
v = V.new(1)
puts v.to_s, "#{v}"
puts V.new(V.new(2)).to_s
puts V.new("s").to_s, V.new(nil).to_s
class V
  def to_s = "{#{n}}"
end
puts v.to_s, "#{v}"
puts V.new(V.new(2)).to_s
puts V.new("s").to_s, V.new(nil).to_s

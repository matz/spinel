# An object `allocate` makes runs no initialize: its Boolean and Range
# ivars read nil until something sets them, as its Integer, String,
# Symbol and Float ones do.
class K
  attr_reader :f, :r, :s, :y, :fl
  def initialize
    @f = true
    @r = (1..3)
    @s = "x"
    @y = :z
    @fl = 1.5
  end
end

k = K.new
p k.f, k.r, k.s, k.y, k.fl
o = K.allocate
p o.f, o.r, o.s, o.y, o.fl
p o.f.nil?, o.r.nil?
o.send(:initialize)
p o.f, o.r

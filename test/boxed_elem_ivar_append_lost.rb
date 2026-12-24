class Hold
  def initialize(v) = (@x = +"x"; @z = nil)
  def x = @x
  def z = @z
  def both(v, w)
    @x = v; @z = w
  end
end
m = +"m"
h = Hold.new(1)
h.both([m, 1][0], [nil, 1][0])
h.x << "!"
p [m, h.x, h.z, h.x.equal?(m)]

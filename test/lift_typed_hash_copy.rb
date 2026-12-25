class Bag
  def initialize = @log = []
  def []=(k, v)
    v << "!"
    @log << v
  end
end
class Req
  attr_accessor :hdrs
  def initialize(x) = @hdrs = x
end
def store(r, key, value)
  r.hdrs[key] = value
end
h = { "a" => "b" }
v = [+"x", 1][0]
store(Req.new(h), "k", v)
store(Req.new(Bag.new), "k", +"y")
v << "#"
p h

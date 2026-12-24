class W
  def initialize; @s = +"a"; end
  def each_v
    r = yield @s
    r << "!"
    self
  end
  attr_reader :s
end
w = W.new
w.each_v(&method(:p))
p w.s
shout = ->(s) { s << "?" }
t = +"hi"
shout.call(t)
puts t

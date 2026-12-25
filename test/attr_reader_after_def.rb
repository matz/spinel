$n = 0
class H
  def initialize = (@s = +"hello")
  def s = ($n += 1; @s)
  attr_reader :s
end
x = H.new
y = x.s
p $n

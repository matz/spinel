class K
  attr_accessor :s
  def initialize; @s = 1r / 2; end
  def go = 1.step(2, @s).to_a
end
k = K.new
k.s = 0.5
p k.go

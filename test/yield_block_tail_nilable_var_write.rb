class K
  def y2 = [yield(1), yield(2)]
  def go = y2 { |q| @h = q }
  def init = @h = nil
end
k = K.new; k.init; p k.go
def z2 = [yield(1), yield(2)]
v = nil
p(z2 { |q| v = q })
p v
def y2 = [yield(1), yield(2)]
p(y2 { |q| $g = q })
p(y2 { |q| d = !d; $g = (d ? 0 : q) })

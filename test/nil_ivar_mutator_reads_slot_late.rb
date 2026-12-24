class T
  def go_nil = (@n2 << fill rescue p $!.class)
  def fill = (@n2 = String.new("x"); "y")
  def n2 = @n2
end
t = T.new
t.go_nil
p t.n2

# An is_a? test on an instance variable of a settled type decides its arm,
# so the arm not taken is not emitted against that type.
class T
  def initialize
    @h = { a: 1 }
    @g = { 0 => { 1 => 2 } }
    @a = [1, 2]
    @s = "s"
    @n = 5
  end
  def go = (@h.is_a?(Float) ? @h * 1.0 : @h)
  def go2 = (@g.is_a?(Float) ? @g * 1.0 : @g)
  def go3 = (@h.is_a?(Integer) ? @h + 1 : @h)
  def go4 = (@h.is_a?(Hash) ? @h.size : @h * 2)
  def go5 = (@a.is_a?(Float) ? @a * 1.0 : @a)
  def go6 = (@s.is_a?(Float) ? @s * 1.0 : @s)
  def go7 = (@n.is_a?(Integer) ? @n + 1 : @n.upcase)
  def go8 = (@h.kind_of?(Float) ? @h * 1.0 : @h)
end
t = T.new
p t.go, t.go2, t.go3, t.go4, t.go5, t.go6, t.go7, t.go8

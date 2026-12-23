# __send__ by a name read out of a Hash whose entries are stored through
# a method's result (another object holding the same Hash): the computed
# name stored there reaches the method it spells.
class Box
  def initialize(v) = @v = v
  def v = @v
end
class T
  def initialize = (@tab = {})
  def on_a(x) = "a #{x}"
  def on_b(x) = "b #{x}"
  def fill(t) = (Box.new(@tab).v[t] = { k: "on_#{t}".to_sym, j: 2.5 }[:k])
  def call(t, x) = __send__(@tab[t], x)
end
o = T.new
o.fill(:a)
puts o.call(:a, 4)
o.fill(:b)
puts o.call(:b, 5)
o.fill(:c)
begin
  o.call(:c, 6)
rescue NoMethodError => e
  puts e.message
end

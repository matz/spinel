# A boxed receiver that may be an object of a class defining zip or cycle
# answers that method's value, beside an Array's zip.
class K
  def zip(*o) = self
  def cycle(n) = 7
  def inspect = "K"
end
class L
  def zip(o) = o.size
end
def t(x)
  p x.zip([4])
  p x.zip([5]) { |a| p a } rescue p $!.class
end
t(K.new); t([1, 2]); t(L.new)
y = ARGV.empty? ? K.new : [1]
p y.cycle(1) { }
z = [[1, 2], K.new][ARGV.size]
p z.zip([3])

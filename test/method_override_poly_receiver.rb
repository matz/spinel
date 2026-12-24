class W
  def keep(x) = x * 2
  def method(n)
    puts "W#method #{n}"
    super
  end
end
class V
  def keep(x) = x * 3
end
objs = [W.new, V.new]
objs.each { |o| p o.method(:keep).call(1) }
def via(o) = o.method(:keep).call(1)
p via(W.new)
p via(V.new)

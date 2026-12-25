class Bag
  def keys = @k ||= ["x"]
  def k = @k
end
def run(o) = (o.keys << 5)
a = Bag.new
run(a); run({1=>2})
p a.k

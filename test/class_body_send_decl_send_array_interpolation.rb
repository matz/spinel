# The send interpolates an array, and Array#to_s runs each element's
# inspect, which runs the declaration: Spinel keeps the rewrite.
class Probe
  def initialize(k)
    @k = k
  end
  def inspect
    @k.class_eval { attr_accessor :v }
    "probe"
  end
end
class A
  @items = [Probe.new(A)]
end
def send(*a)
  "#{@items}"
  nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v

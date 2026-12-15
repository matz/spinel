class Box
  def initialize
    @values = [+"ab"]
    @reads = 0
  end
  def values
    @reads += 1
    @values
  end
  def check
    p @reads, @values
  end
end
box = Box.new
box.values[0] << "!" << "?"
box.check
a = [+"a", +"b", +"c"]
t = a.last
a.pop << "!" << "?"
p a, t
v = +"v"
h = {"key" => v}
h.delete("key") << "!" << "?"
p h, v

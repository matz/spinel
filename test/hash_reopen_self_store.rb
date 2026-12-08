class Hash
  def put(k, v) = self.store(k, v)
  def put_bare(k, v) = store(k, v)
end

class Loud < Hash
  def []=(k, v)
    puts "loud"
    super
  end
end

h = {a: 1}
p h.put(:b, 2)
p h.put_bare(:c, 3)
p h

l = Loud.new
l.put(:x, 1)
l.put_bare(:y, 2)
p l

s = {"k" => "v"}
p s.put("m", "n")
p s

def side(x)
  puts "side #{x}"
  x
end
n = {1 => 1.5}
n.put(side(2), side(2.5))
p n

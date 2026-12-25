# A variable read through a reader before it is set, where NilClass or Object has
# a method of the name too: the object's Integer or Float and nil's answer may be
# held differently (one may be nil), and the object's answer stays what it is.
class In
  attr_accessor :v, :w
  def num = 3
  def rate = 3.5
  def size = 8
end

class Holder
  attr_accessor :nx
end

class NilClass
  def v = 77
  def w = 7.5
  def size = (ARGV.empty? ? 4 : nil)
end

class Object
  def num = (ARGV.empty? ? nil : 4)
  def rate = (ARGV.empty? ? nil : 1.5)
end

h = Holder.new
h.nx.num
puts "unused"
h.nx.rate
x = h.nx
x.num
[1].each { |i| h.nx.num }
def drop(h)
  h.nx.rate
  :dropped
end
p drop(h)

h.nx = In.new
h.nx.v = 5
h.nx.w = 1.5
p h.nx.v, h.nx.w, h.nx.size, h.nx.num, h.nx.rate
x = h.nx
p x.v, x.num

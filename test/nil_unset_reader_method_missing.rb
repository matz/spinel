# Object's method_missing answers for the nil of a variable read through a
# reader before it is set.
class In
  def num = 3
  private def hidden = 4
end

class Holder
  attr_accessor :nx
end

class Object
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(*) = true
end

h = Holder.new
p h.nx.zork
p h.nx.zork(1)
x = h.nx
p x.zork
h.nx = In.new
p h.nx.num, h.nx.zork, h.nx.hidden

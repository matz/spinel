# A computed name on a typed receiver must reach the same hooks as clone.
class Box
  attr_reader :n
  def initialize(n) = @n = n
  def initialize_clone(other)
    @n = other.n + 10
  end
end

class Item
  attr_reader :n
  def initialize(n) = @n = n
  def initialize_copy(other)
    @n = other.n + 20
  end
end

name = "du" + "p"
other = name
target = other
target.replace("clone")
box = Box.new(1)
box.freeze
copy = box.send(name)
p copy.n, box.n, copy.frozen?, copy.equal?(box)
p Item.new(2).public_send("cl" + "one").n
p box.__send__("clone".to_sym).n

class Uncopyable
  undef_method :clone
end
begin
  Uncopyable.new.send("cl" + "one")
rescue NoMethodError => e
  p e.class
end
p box.send("CLONE".downcase).n

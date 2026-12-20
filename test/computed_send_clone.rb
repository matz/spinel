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

def rename(name)
  name.replace("clone")
end

key = "du" + "p"
other = key
key = other
rename(other)
p box.public_send(key).n

original = "d" + "u"
alias_name = original.concat("p")
forwarded = alias_name
alias_name = forwarded
original.replace("clone")
p box.send(alias_name).n

copy_by_name = ->(method_name) do
  method_name = "du" + "p" if ARGV.size > 99
  saved = method_name
  method_name = saved
  box.send(method_name)
end
p copy_by_name.call("clone").n

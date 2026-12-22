# A store into what a method returns, where the method returns self or nil, or
# a parameter or nil, widens the caller's Array.
class Object
  def presence = (self unless respond_to?(:empty?) && empty?)
  def self_or_nil
    return self if size > 0
    nil
  end
end

c = [1]
d = c.presence
d << "x"
p c, d.equal?(c)

a = [1.5]
a.self_or_nil << :u
p a

s = ["q"]
(s.presence || []) << 2
p s

h = {a: 1}
h.presence["b"] = 2
p h

class Box
  def initialize = @items = [1]
  def add
    d = @items.presence
    d << "iv"
    @items
  end
end
p Box.new.add

def keep_if(v, f) = (v if f)
b = [1]
keep_if(b, true) << "y"
p b

t = [1, 2, 3]
p t.presence.sum, "s".presence, 5.presence

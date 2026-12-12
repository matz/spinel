# An attribute write whose value is read (`x = (c.attr = v)`), on a value
# typed as a base class, reaches the writer a subclass's attr_accessor
# makes: it raised NoMethodError naming the base class, though the
# statement form of the same write worked.
class Coin
end

class Gold < Coin
  attr_accessor :karat
end

class Silver < Coin
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

c = mk(0)
x = (c.karat = 5)
p x, c.karat
s = mk(1)
begin
  y = (s.karat = 1)
  p y
rescue NoMethodError => e
  puts e.message
end

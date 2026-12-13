# NoMethodError's message for a call on a value typed as a base class names
# the class the object is, as CRuby's does: the base class's name was
# written into the message.
class Coin
end

class Gold < Coin
end

class Silver < Coin
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

def side = (puts "side"; mk(1))

x = mk(1)
begin
  x.nope(1, 2)
rescue NoMethodError => e
  puts e.message
  p e.receiver.class, e.args
end
begin
  side.nope
rescue NoMethodError => e
  puts e.message
  p e.receiver.class
end
begin
  mk(0).nope
rescue NoMethodError => e
  puts e.message
end
begin
  Coin.new.nope
rescue NoMethodError => e
  puts e.message
end

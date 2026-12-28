# A module prepended to Object with raise and loop of its own: Kernel's answer until the prepend has run
module Own
  def raise(*a) = super(ArgumentError, "own")
  def loop = :own
end

def failing
  raise "x"
rescue => e
  p e.class, e.message
end
def looping = loop { break 3 }

failing
p looping
class Object; prepend Own; end
failing
p looping

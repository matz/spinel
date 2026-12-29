# A module prepended to Object with a raise of its own: Kernel's answer until the prepend has run
module Own
  def raise(*a) = super(ArgumentError, "own")
end

def failing
  raise "x"
rescue => e
  p e.class, e.message
end

failing
class Object; prepend Own; end
failing

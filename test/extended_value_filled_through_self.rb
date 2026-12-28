# A module's method stores into the Array an `extend` gave the module, one a constant holds: what the Array holds is not only
# what the program puts in by name.
class Apple
  def eat = :apple
end

class Pear
  def eat = :pear
end

module Fill
  def fill(x) = push(x)
end

def any(x) = Marshal.load(Marshal.dump(x))

ITEMS = [Apple.new]
ITEMS.extend(Fill)
r = any(3)
r = ITEMS if ARGV.empty?
r.fill(Pear.new)
p ITEMS.last.eat

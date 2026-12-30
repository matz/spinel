# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def each
    yield 1
  end
end
o = Bag.new
o.each { |x| p x }
def o.each = 5
p o.each
d = o.dup
d.each { |x| p [:d, x] }

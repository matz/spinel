# A call on the nil a loop-tailed method answers goes to NilClass's
# method_missing, not to the method_missing of the class it returns early.
class NilClass
  def method_missing(name, *args)
    "nil got #{name}"
  end
end

class Pt
  attr_accessor :x
  def initialize(x); @x = x; end
  def method_missing(name, *args)
    "pt got #{name}"
  end
end

def ob(n)
  return Pt.new(n) if n > 1
  while false; end
end

p ob(0).zork
p ob(3).zork
p ob(0).x
p ob(3).x

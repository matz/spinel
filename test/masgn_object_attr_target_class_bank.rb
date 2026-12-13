# A multiple assignment of an object into an attribute target, in a program
# where no value is typed boxed: the object is boxed to be destructured and
# its part is unboxed into the attribute's class through the class bank's
# checked unbox, so the bank is kept (the link failed without it).
class Jewel
  def tag = 2
end
class Box
  attr_accessor :w
  def initialize = @w = Jewel.new
  def put
    self.w, = Jewel.new
    w.tag
  end
end
p Box.new.put

# The class a call answers on an element of another one-class Array
# (oa_elem_call_evidence) does not narrow an Array that also holds a box
# whose class facts leave it open: a method_missing answer may be any value
# (here an Integer), and narrowed to the call's class the push would store
# the box as an object of that class. bt stays boxed (infer-test checks it).
class Fit
  def initialize(k) = @k = k

  def encode(n)
    b = IO::Buffer.new(n)
    b.set_value(:U8, 0, n + @k)
    b
  end

  def method_missing(name, *args)
    name == :checksum ? 42 : super
  end

  def respond_to_missing?(name, priv = false) = name == :checksum || super
end

class Model
  def initialize
    @fits = []
  end

  def add(f)
    @fits << f
  end

  def run(n)
    bt = []
    bt << @fits[0].encode(n)
    bt << @fits[0].checksum
    bt.map(&:class)
  end
end

m = Model.new
m.add(Fit.new(1))
p m.run(3)

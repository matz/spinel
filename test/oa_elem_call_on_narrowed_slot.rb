# An Array filled with what a method answers on an element of another
# Array of one class (`bt << @fits[0].encode(n)`) narrows to that answer's
# class. narrow_object_arrays decides @fits again each round, and while it
# does, @fits[0] reads boxed, so the call read boxed too and gave bt no
# class: bt stayed a boxed Array and Store#sum's buf, which bt[0] is passed
# to, took a boxed IO::Buffer. The call is now asked with its receiver
# pinned to the class @fits narrowed to last round, which holds only if
# @fits narrows to it again (infer-test checks bt and buf are typed).
class Store
  def sum(buf, n)
    s = 0
    n.times { |i| s += buf.get_value(:U8, i) }
    s
  end
end

class Fit
  attr_reader :store

  def initialize(k)
    @k = k
    @store = Store.new
  end

  def encode(n)
    b = IO::Buffer.new(n)
    n.times { |i| b.set_value(:U8, i, i + @k) }
    b
  end
end

class Model
  # @rbs @fits: Array[Fit]

  def initialize
    @fits = []
  end

  def add(f)
    @fits << f
  end

  # an empty seed filled by a push
  def run(n)
    bt = []
    bt << @fits[0].encode(n)
    @fits[0].store.sum(bt[0], n)
  end

  # a literal holding the call
  def lit(n)
    bt = [@fits[1].encode(n)]
    @fits[1].store.sum(bt[0], n)
  end

  # the element a walk's block parameter is (this one narrowed before too:
  # the parameter keeps its type of last round)
  def walk(n)
    bt = []
    @fits.each { |f| bt << f.encode(n) }
    bt.sum { |b| @fits[0].store.sum(b, n) }
  end

  # `&.`, which answers nil for an element that is not there
  def safe(n)
    bt = []
    bt << @fits[0]&.encode(n)
    bt << @fits[7]&.encode(n)
    [bt.size, bt[1].nil?]
  end
end

m = Model.new
m.add(Fit.new(1))
m.add(Fit.new(2))
p m.run(3)
p m.lit(3)
p m.walk(2)
p m.safe(2)

# spinel: rbs-seed-run
# A program with an Array subclass and calls the subclass seed pass cannot
# trace (a send by a computed name, to a keyword the **rest takes or a
# parameter after the rest, instance_variable_set, a Method). The
# slots those calls can carry a UcbPage into box, so the UcbPage keeps its class.
# An Array[Integer]? return no such call reaches (a send of one argument
# cannot call a method of two) stays typed: rows built
# from it are the Array[Array[Integer]] the ivar seed declares, not a
# contradiction of it.
class UcbPage < Array
end

class UcbFrag
  def initialize
    @rows = []
  end

  def range(at, len)
    return nil if at < 0
    [at, len]
  end

  def add(at, len)
    r = range(at, len)
    return if r.nil?
    @rows << [r[0], r[0] + r[1]]
  end

  def rows = @rows
end

class UcbBox
  attr_accessor :v

  def initialize
    @w = [0]
  end

  def w = @w

  def take(a) = a.class.to_s
end

class UcbKw
  def keep(**o)
    @k = o[:value]
  end

  def last(*xs, l)
    @l = l
  end

  def k = @k
  def l = @l
end

b = UcbBox.new
name = ARGV.empty? ? "v=" : "x"
b.send(name, UcbPage.new([1]))
puts b.v.class
iv = ARGV.empty? ? :@w : :@x
b.instance_variable_set(iv, UcbPage.new([2]))
puts b.w.class
puts b.method(:take).call(UcbPage.new([3]))
kw = UcbKw.new
kname = ARGV.empty? ? "keep" : "x"
kw.send(kname, value: UcbPage.new([4]))
puts kw.k.class
lname = ARGV.empty? ? "last" : "x"
kw.send(lname, 0, 0, UcbPage.new([5]))
puts kw.l.class
f = UcbFrag.new
f.add(3, 2)
f.add(-1, 2)
p f.rows

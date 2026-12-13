# `x.attr op= v`, `x.attr ||= v` and `x.attr &&= v` on a value typed as a
# base class call the reader and writer of the class the object is: the
# store went to the base class's member, so a subclass's own writer was
# skipped (`&&=` wrote 7 where Gold's writer adds 1000) and an accessor only
# a subclass has raised NoMethodError.
class Coin
  attr_accessor :v
end

class Gold < Coin
  attr_accessor :karat
  def v=(x)
    @v = x + 1000
  end
end

class Silver < Coin
end

#: (Integer) -> Coin
def mk(i) = i.even? ? Gold.new : Silver.new

c = mk(0)
c.v = 1
c.v &&= 7
p c.v
c.v += 1
p c.v
c.v ||= 3
p c.v

c.karat = 1
c.karat += 1
p c.karat
d = mk(0)
d.karat ||= 5
p d.karat
d.karat &&= 7
p d.karat

s = mk(1)
s.v ||= 4
p s.v
begin
  s.karat += 1
rescue NoMethodError => e
  puts e.message
end

# under defined? an op-assign is "assignment", also where a class below
# re-declares the accessor
class Plain
  attr_accessor :v
  def initialize = @v = 1
end

class PlainSub < Plain
  attr_accessor :v
end

pl = Plain.new
p defined?(pl.v += 1), defined?(pl.v ||= 2), pl.v

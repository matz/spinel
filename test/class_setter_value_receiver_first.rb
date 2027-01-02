# `recv.mark = v` read as a value where recv is a class chosen as the call runs: the receiver is evaluated before v, and
# a v that assigns the receiver's variable leaves the class it is sent to alone.
class Plain
  class << self
    attr_accessor :mark
  end
end
class Custom
  def self.mark=(v)
    puts "custom"
    @mark = v
    :ignored
  end
  def self.mark = @mark
  def one = :one
end
def receiver(flag)
  puts "receiver"
  flag ? Plain : Custom
end
def object(flag)
  puts "object"
  flag ? Plain.new : Custom.new
end
def rhs(v)
  puts "rhs"
  v
end
def by_method(flag) = (receiver(flag).mark = rhs(7))
def by_object(flag) = (object(flag).class.mark = "s" + rhs("t"))
def by_local(k)
  p(k.mark = (k = Custom; rhs(9)))
  k
end
p by_method(true), by_method(false)
p Plain.mark, Custom.mark
p by_object(true), by_object(false)
p Plain.mark, Custom.mark
p by_local(Plain)
p Plain.mark, Custom.mark
# and a v that raises, or a receiver that does
def by_div(flag, d)
  r = (receiver(flag).mark = 4 / d)
  p r
rescue ZeroDivisionError
  puts "zero"
end
def by_pick(d)
  p(([Plain, Custom][4 / d]).mark = rhs(3))
rescue ZeroDivisionError
  puts "zero"
end
by_div(true, 0)
by_div(false, 2)
by_pick(0)
by_pick(4)

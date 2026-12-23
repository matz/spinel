# A writer on a receiver declared as Base: the subclass's own writer runs for
# an instance of the subclass, and the assignment answers its argument.
def val=(v)
  puts "top #{v}"
  :top
end
public :val=
class Base; end
class F < Base
  def val=(v)
    puts "f #{v}"
    [v]
  end
end
#: (Base) -> void
def go(x)
  r = (x.val = 5)
  p r
  y = (x.val = "s")
  p y
end
go(F.new); go(Base.new)

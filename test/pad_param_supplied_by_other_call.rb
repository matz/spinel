# A call that leaves a required parameter out raises ArgumentError, and
# gives the parameter no placeholder type where another call supplies it:
# the empty Array an attribute hands over stays one a String goes into
class A
  attr_reader :xs
  def initialize
    @xs = []
  end
end
def keep(list)
  keep if ARGV.size > 99
  $kept = list
end
a = A.new
keep(a.xs)
$kept << "s"
p a.xs
def m(a, b) = a
p((m(1) rescue :arity))
def f(x)
  f if ARGV.size > 9
  x + 1
end
p f(2)

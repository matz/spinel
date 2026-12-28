# A Range of the program's objects steps by the succ that stands as it walks.
class Step
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ = Step.new(@n + 1)
  def <=>(o) = @n <=> o.n
end
class Step2 < Step; end
def walk(a, b) = (a..b).map(&:n)
def boxed(a, b) = ([a, 1][0]..[b, 1][0]).to_a.map { |x| x.n }
p walk(Step.new(1), Step.new(5))
p boxed(Step.new(1), Step.new(5))
p (Step2.new(1)..Step.new(4)).to_a.size
class Step
  def succ = Step.new(@n + 2)
end
p walk(Step.new(1), Step.new(5))
p boxed(Step.new(1), Step.new(5))
p (Step2.new(1)..Step.new(4)).to_a.size
class Step
  undef_method :succ
end
begin
  p walk(Step.new(1), Step.new(5))
rescue TypeError => e
  puts e.message
end

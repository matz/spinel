# x.first(&expr): the builtin leaves the block unused, and the expression still runs, beside a class whose own first takes it
class Own
  def self.first(&b) = [:own, b.call]
  def self.flatten(&b) = [:flat, b.call]
end
def make_blk(n)
  puts "made #{n}"
  proc { n }
end
def go(x) = x.first(&make_blk(7))
def flat(x) = x.flatten(&make_blk(8))
def sent(x) = x.__send__(:first, &make_blk(9))
p go(Own)
p go([3, 4])
p flat(Own)
p flat([[3], 4])
p sent(Own)
p sent([5, 6])

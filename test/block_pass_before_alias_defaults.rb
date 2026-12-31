# Evaluate the passed operands and block before binding any defaults,
# including through an alias that reads its called name.
def mark(value)
  p value
  value
end

def make_block
  mark(:block)
  proc {}
end

def run(x = mark(:default), &b)
  p __callee__
end
alias again run

again(&(mark(:sequence); proc {}))
again(&make_block)

class Receiver
  def take(a = mark(:positional), b: mark(:keyword), &blk)
    p [a, b, __callee__]
  end
  alias other take
end

r = Receiver.new
r.other(&make_block)
r.other(mark(:arg), &make_block)
r.other(b: mark(:key), &make_block)

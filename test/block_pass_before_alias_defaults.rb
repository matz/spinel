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

def select_block(v = $change.call, &b)
  [b, __callee__]
end
alias choose select_block

blk = proc { :old }
$change = proc { blk = proc { :new }; 0 }
chosen, name = choose(&blk)
p [chosen.call, name, blk.call]

class Receiver
  def select_keyword(value: $replace.call, &blk)
    [blk, __callee__]
  end
  alias choose_keyword select_keyword
end
callback = proc { :before }
$replace = proc { callback = proc { :after }; 1 }
chosen, name = Receiver.new.choose_keyword(&callback)
p [chosen.call, name, callback.call]

class Holder
  def check
    @blk = proc { :original }
    $change = proc { @blk = proc { :updated }; 0 }
    chosen, name = choose(&@blk)
    p [chosen.call, name, @blk.call]
  end
end
Holder.new.check

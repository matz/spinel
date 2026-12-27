# `blk[]` and `blk === x` on a block parameter send the program's own `[]` or
# `===` where Proc's is redefined: they do not run the block's body.
module Index
  def [](*) = "own []"
  def ===(*) = "own ==="
end
Proc.prepend(Index)

def index(&b) = b[1]
def case_eq(&b) = b === 1
def both(&b)
  r = b[1]
  [r, b.call(2), yield(3)]
end
p index { |x| x + 1 }
p case_eq { |x| x + 1 }
p both { |x| x + 1 }
p proc { 1 }[]

# A recursive yielder takes a Proc. Its captures and return still
# belong to the caller, however many methods pass the block along.
def visit(n)
  yield n
  visit(n - 1) { nil } if n > 0
  nil
end

def inner(n, &block) = visit(n, &block)
def middle(n, &block) = inner(n, &block)
def outer(n, &block) = middle(n, &block)

def collect
  seen = []
  outer(2) { |k| seen << k; return seen }
  :missed
end
p collect

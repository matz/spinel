# A yielding method that also keeps its &block as a value is emitted as
# one function taking the block as a proc. Its return, the empty Array
# held in the caller's local, is typed only after that; the function
# returns the Array, not the Integer slot declared for a return not typed
# yet.
def run(m, &blk)
  $saved = blk
  yield m
  m
end

def work
  m = []
  r = run(m) { |a| a << 1 }
  r.size + 1
end

p work

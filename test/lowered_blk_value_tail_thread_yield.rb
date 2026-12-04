# Two methods emitted as functions taking the block as a proc: `run`
# yields in a Thread body, `outer` keeps its &block as a value and ends in
# a call to `run`. Both returns were not typed yet when they were lowered;
# `outer` answers run's Array, not the Integer slot declared for it.
def run
  if block_given?
    Thread.new { yield 5 }.value
    []
  else
    :none
  end
end

def outer(&blk)
  $s = blk
  yield 1
  run { |x| x }
end

p outer { |x| x }
p run

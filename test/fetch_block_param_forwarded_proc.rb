# A method's `&b` handed on to fetch, the method spliced at a call that
# passes a proc value (`&pr`, a local holding the block): the proc is the
# fetch's block, called with the index that is outside the Array.
def ifetch(a, &b) = [10, 20, 30].fetch(a, &b)
def ffetch(a, &b) = [1.5, 2.5].fetch(a, &b)
def sfetch(a, &b) = ["x", "y"].fetch(a, &b)

def relay(x, &blk)
  pr = blk
  ifetch(x, &pr)
end
p relay(9) { |i| i * 100 }
p relay(1) { |i| i * 100 }

pr = proc { |i| i * 7 }
p ifetch(9, &pr)
p ffetch(5, &proc { |i| i / 2.0 })
p sfetch(4, &proc { |i| "z#{i}" })
p ifetch(-1, &pr)
p ifetch(7, &proc { |i| "s#{i}" })

begin
  ifetch(5, &nil)
rescue IndexError => e
  puts e.message
end

# the def of the method in the very block it is given
def af(*a, &b) = [10, 20, 30].fetch(*a, &b)
p af(9) { |i| begin; rescue StandardError; def af(x = nil) = 1..3; end; i * 100 }

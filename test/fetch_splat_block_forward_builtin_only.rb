# Hash#fetch handed a splat of a length the run gives and the method's own
# block, in a program with no fetch of its own: split by the splat's
# length, each count taking the block, directly and through a send.

def hf(*a, &b) = { a: 1, b: 2 }.fetch(*a, &b)
p hf(:a)
p hf(:z, 0)
p hf(:z) { |k| k.to_s * 2 }
begin
  hf(:z)
rescue KeyError => e
  puts e.message
end

def hs(m, *a, &b) = { a: 1, b: 2 }.__send__(m, *a, &b)
p hs(:fetch, :z) { |k| k.to_s * 3 }
p hs(:fetch, :a)

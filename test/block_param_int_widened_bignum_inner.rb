# A block parameter an inner block may overwrite with a Bignum holds the
# Integer it is given until then, whether the block runs inlined at a yield
# or a blk.call, or as a Proc called later.
def via_blk(&blk) = blk.call(42)
def via_yield = yield(43)

via_blk do |n|
  ARGV.each { n = 1 << 70 }
  puts n
end
via_blk do |n|
  [1].each { n = 1 << 70 }
  puts n
end
via_yield do |n|
  ARGV.each { n = 1 << 70 }
  puts n
end

pr = proc do |n|
  ARGV.each { n = 1 << 70 }
  p n
end
pr.call(44)
pr.call(1 << 80)
pr.call
lam = lambda do |n|
  [2].each { n = n * (1 << 64) }
  n
end
p lam.call(3)

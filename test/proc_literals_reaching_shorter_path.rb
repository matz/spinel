# When a long path reaches an intermediate proc local near the depth cap
# (so its continuation is cut off at max_depth 16) before a shorter branch
# reaches the same local with remaining budget, value-origin deduplication
# must re-explore at the shallower depth so both reaching lambdas have
# their parameters widened.

def run(&blk)
  blk.call("hello")
end

c = ARGV.size > 0
base = c ? lambda { |s| s.upcase } : lambda { |s| s.downcase }
mid = (base)
d1 = (mid)
d2 = (d1)
d3 = (d2)
d4 = (d3)
d5 = (d4)
d6 = (d5)
# Long branch visits `mid` at depth 14 (hitting max_depth 16 before `base`'s
# lambdas); short branch revisits `mid` at depth 2 with budget to reach them.
choice = c ? d6 : mid
puts run(&choice)

# Runtime-selected branches whose arms alias the same single lambda literal
# (bare or parenthesized) still pass through the boxed proc channel and must
# widen its parameter to POLY.
original = lambda { |s| s[0] }
selected = c ? original : original
puts run(&selected)
original2 = lambda { |s| s[1] }
selected_paren = (c ? original2 : original2)
puts run(&selected_paren)

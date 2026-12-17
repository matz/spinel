# A builtin Enumerable method written in Ruby (count, sum, min_by, ...)
# called with `&b` where the local b may be nil: a nil b passes no block,
# as CRuby's `&nil` does, and a Proc is the block.
def pick(flag) = flag ? proc { |x| x > 1 } : nil
[false, true].each do |flag|
  b = pick(flag)
  p [1, 2, 2].count(&b)
  p [1, 2, 2].count(*[], &b)
  p (1..3).count(&b)
end
h = ARGV.size > 5 ? proc { |k, v| v > 1 } : nil
p({ a: 1, b: 2 }.count(&h))
s = nil
s = proc { |x| x * 2 } if ARGV.size > 5
p [1, 2].sum(&s)
p [3, 1].min_by(&s).class
p [1, 2].each_slice(1, &s).class

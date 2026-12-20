# A splat of a block or method parameter the body also assigns, into a
# builtin of a fixed count: each call spreads what the parameter holds
# then, not what the assignment alone would type it as.
s = "hello"
[[], ["l", 1, 2], ["o"]].each do |x|
  begin
    p s.index(*x)
  rescue ArgumentError => e
    p e.message
  end
  x = nil if ARGV.size > 99
end

[[], ["l", 1, 2]].each do |x|
  begin
    p s.index(*x)
  rescue ArgumentError => e
    p e.message
  end
  x = 5 if ARGV.size > 99
end

def m(s, a)
  a = ["z"] if a.empty?
  s.index(*a)
end
p m("hello", []), m("hello", ["l", 3])

[1, 2].each do |k|
  k = 0 if ARGV.size > 9
  p({1 => :a, 2 => :b}.fetch(*k))
end

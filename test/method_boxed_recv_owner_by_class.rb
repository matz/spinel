# Method#owner of a builtin's Method on a value whose class only the run time
# knows: the owner its class has (the class's own, Enumerable's, Kernel's).
[[3, 1, 2], 5, 2.5, "s", :y, nil, true, {a: 1}, (1..2), Rational(1, 2)].each do |v|
  n = [:frozen?, :itself][ARGV.size]
  m = [:inspect, :itself][ARGV.size]
  p [v.method(n).owner, v.method(m).owner]
end
v = [[3, 1, 2], 0][ARGV.size]
p v.method([:each_slice, :itself][ARGV.size]).owner, v.method([:!, :itself][ARGV.size]).owner

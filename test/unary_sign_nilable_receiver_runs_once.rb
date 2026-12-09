# -x and +x run x once when x may be nil: the Proc's call below, and its
# argument p(...), print once each.

q = proc { |r| r }
f = proc { |r| r * 1.5 }
n = proc { |r| r > 0 ? r : nil }

puts(-q.call(p(3)))
puts(+q.call(p(4)))
puts(-f.call(p(2)))
puts(+f.call(p(2)))
puts(-(-q.call(p(5))))
p({-q.call(p(6)) => 1})
begin
  puts(-n.call(p(-1)))
rescue NoMethodError => e
  puts e.class
end

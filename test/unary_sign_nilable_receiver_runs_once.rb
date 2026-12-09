# -x and +x evaluate x once when x may be nil: each p(...) argument below
# prints once, and so does each call of the Proc that prints.

q = proc { |r| r }
f = proc { |r| r * 1.5 }
n = proc { |r| r > 0 ? r : nil }
loud = proc { |r| puts "call"; r }

puts(-q.call(p(3)))
puts(+q.call(p(4)))
puts(-f.call(p(2)))
puts(+f.call(p(2)))
puts(-(-q.call(p(5))))
p({-q.call(p(6)) => 1})
puts(-loud.call(7))
begin
  puts(-n.call(p(-1)))
rescue NoMethodError => e
  puts e.class
end

# a Range's methods on a boxed receiver that is no Range
def t
  p yield
rescue NoMethodError => e
  puts e.message
end
x = [{ a: 1 }, 5][ARGV.size]
t { x.begin }
t { x.end }
t { x.first }
t { x.last }
t { x.exclude_end? }
[5, "s", :s, 1.5, nil, true, [1, 2], (1..3), (1.0..2.0), ("a".."c"), Object.new].each do |v|
  t { v.begin }
  t { v.end }
  t { v.exclude_end? }
end

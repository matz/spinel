[10].each do |v|
  define_method(:m1) { |a:, b: 2| a + b + v }
end
p m1(a: 1)

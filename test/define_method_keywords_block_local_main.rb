# A keyword define_method at the top level whose block reads the enclosing
# block's local.
[10].each do |v|
  define_method(:m1) { |a:, b: 2| a + b + v }
end
p m1(a: 1)

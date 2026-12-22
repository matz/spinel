# A keyword define_method in a class body whose block reads the enclosing
# block's local.
class C
  [100].each do |v|
    define_method(:m2) { |a:, b: 3| a + b + v }
  end
end
p C.new.m2(a: 1)

# A Struct's each_pair and each_with_index with no block walk its members whatever the program makes private of to_h and
# to_a, and are refused when they are private themselves
def t
  p yield
rescue NoMethodError => e
  puts e.message
end
H = Struct.new(:a, :b)
class H; private :to_h; end
t { H.new(3, 4).each_pair.to_a }
A = Struct.new(:a, :b)
class A; private :to_a; end
t { A.new(3, 4).each_with_index.to_a }
E = Struct.new(:a, :b)
class E; private :each_pair, :each_with_index; end
t { E.new(3, 4).each_pair.to_a }
t { E.new(3, 4).each_with_index.to_a }
t { E.new(3, 4).each_pair { |k, v| p [k, v] } }
class E; def pairs = each_pair.to_a; end
t { E.new(3, 4).pairs }

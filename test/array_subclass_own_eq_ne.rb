class A2 < Array; def ==(o) = false; end
class H2 < Hash; def ==(o) = false; end
b = A2.new([1]); p b != b
c = H2.new; p c != c

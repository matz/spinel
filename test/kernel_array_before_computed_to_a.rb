# A definer whose name the program computes keeps the call of Array(o): the name may be to_a.
class Computed; end
[:to_a].each { |n| Computed.define_method(n) { [7, 8] } }
p Array(Computed.new).size
class Computed; def to_a = [7, 8]; end

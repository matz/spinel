# `p` is Numeric's alias of div and Integer's own def: a bare `p(2)` in a
# method of Comparable's is one or the other by the receiver's class.
class Numeric; alias p div; end
class Integer; def p(x) = "I#{x}"; end
module Comparable; def asked = p(2); end
puts 7.asked
puts 7.5.asked

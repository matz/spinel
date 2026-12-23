class E; def to_hash = {7 => 8}; end
class F; def to_hash = {7 => 9, 1 => 1}; end
h = {7 => 1, "a" => :b}
p h.merge(E.new) { |k, o, n| [o, n] }          # typed object: fixed by 372a86f89
[E.new, F.new].each { |q| p h.merge(q) { |k, o, n| [o, n] } }   # same arm, argument read out of a mixed Array

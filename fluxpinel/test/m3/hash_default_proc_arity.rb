def try
  p yield
rescue TypeError, ArgumentError => e
  p [e.class, e.message]
end
def one(a) = a
def two(h, k) = [h.class, k]
def named(h, k, z:) = k

# a lambda takes the Hash and the key
try { Hash.new(&->() {}) }
try { Hash.new(&->(a) {}) }
try { Hash.new(&->(a, b, c) {}) }
try { Hash.new(&->(a, b, c, *d) {}) }
try { Hash.new(&->(a, b, k:) {}) }
try { Hash.new(&lambda { |a| a }) }
try { Hash.new(&method(:one)) }
try { Hash.new(&method(:named)) }
try { Hash.new(capacity: 3, &->(a) {}) }
try { Hash.new(&->(h, k) { [h.class, k] })[1] }
try { Hash.new(&->(*a) { a.size })[1] }
try { Hash.new(&->(h, k = 7) { k })[1] }
try { Hash.new(&->(h, *k) { k })[1] }
try { Hash.new(&->(h, k, c = 3) { [k, c] })[1] }
try { Hash.new(&->(h, k, z: 4) { [k, z] })[1] }
try { Hash.new(&method(:two))[1] }

# a Proc and a Symbol take any count
try { Hash.new(&proc { |a| a.class })[1] }
try { Hash.new(&proc { |a, b, c| [b, c] })[1] }
try { Hash.new(&:class).class }

# default_proc=, which leaves the Hash as it was
h = Hash.new(5)
try { h.default_proc = ->(a) {} }
try { h.default_proc = ->(a, b, c) {} }
try { h.default_proc = method(:one).to_proc }
p h[1], h.default_proc
try { h.default_proc = ->(a, b) { b }; h[1] }
try { h.default_proc = proc { |a| a.class }; h[1] }
try { h.default_proc = :class.to_proc; h.class }

# a subclass
class Sub < Hash; end
class Own < Hash
  def initialize = super(&->(a) {})
end
try { Sub.new(&->(a) {}) }
try { Sub.new(&->(a, b) { b })[4] }
try { Own.new }
try { Sub.new.default_proc = ->(a) {} }

# spinel: reject-unsupported: calls itself recursively
# Methods that call each other with a block that yields: the value of a
# yield is its blocks' tails, and each tail here is a yield of the other
# method again. Asking whether such a value can be nil, or what a boxed
# one holds, followed the tails without end and the compiler overran its
# stack. The walk stops at a method whose tails it is already visiting, and
# the program is refused, as a method that uses its block and calls itself
# is.

# two methods, a boxed value printed
def a(n); p(yield); b(n - 1) { yield } if n > 0; end
def b(n); a(n) { yield }; end
a(1) { 1 }
a(0) { "s" }

# three methods, an Integer or nil value
def c1(n); x = yield; p x; c2(n - 1) { yield } if n > 0; end
def c2(n); c3(n) { yield }; end
def c3(n); c1(n) { yield }; end
c1(2) { 1 }
c1(0) { nil }

# the own block handed on to then and instance_eval
def t1(n, &) = n > 0 ? t2(n - 1) { |v| yield v } : 5.then(&)
def t2(n, &) = t1(n, &)
p t1(2) { |v| v > 3 ? nil : v }
def e1(n, &) = n > 0 ? e2(n - 1) { |v| yield v } : 5.instance_eval(&)
def e2(n) = e1(n) { |v| yield v }
p e1(2) { |v| v.nil? ? 1 : nil }

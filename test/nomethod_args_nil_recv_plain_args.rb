# A call on a nil receiver (an Array-or-nil value) raises NoMethodError
# naming the call's literal and variable arguments.
def t
  yield
rescue NoMethodError => e
  p [e.name, e.args]
end
a = [1, 2]
t { a.slice(9..10).reduce(1) }
t { a.slice(9..10).first(1) }
t { a.slice(9..10).push(5) }
b = a.slice(9..10)
t { b.reduce(1) }
op = 1
t { a.slice(9..10).reduce(op) }
c = a.slice(9..10)
t { c.fetch(0, :d) }
t { c.dig(0) }
t { c.include?(op) }

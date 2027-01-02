# `join(*list, **opts)` and `join(*list, last)` on a value that may be an Array,
# where a class of the program has a `join` with a rest: the Array takes the
# elements as its arguments, and keywords only when there are some.
class Lines
  def self.join(*a, **kw) = [:own_join, a, kw]
end

def with_keywords(t, a, kw) = t.join(*a, **kw)
def with_last(t, a, last) = t.join(*a, last)
def err
  yield
rescue ArgumentError, TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

p with_keywords(Lines, [1], { b: 2 }), with_keywords(Lines, (1..12).to_a, {})
p with_keywords(["a", ["b", 1]], ["-"], {}), with_keywords(["a", "b"], [], {})
p with_keywords(["a", "b"], [nil], {})
err { with_keywords(["a", "b"], [], { c: 3 }) }
err { with_keywords(["a", "b"], ["-"], { c: 3 }) }
err { with_keywords(["a"], (1..12).to_a, {}) }
err { with_keywords({ a: 1 }, ["-"], {}) }

p with_last(Lines, [1], 2), with_last(["a", "b"], [], "+")
err { with_last(["a", "b"], ["-"], "+") }

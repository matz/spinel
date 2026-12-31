require_relative "yieldhash"
p YieldHash.one({a: 2}) { |value, **kw| [value, kw] }
p YieldHash.two({a: 3}) { |n, value, **kw| [n, value, kw] }
p YieldHash.one({}) { |*values, **kw| [values, kw] }
p YieldHash.one({a: 4}) { |value| value }
p YieldHash.two(5) { |a, b| [a, b] }
p YieldHash.one({a: 6}) { |*values, **kw| [values, kw] }
p YieldHash.two({a: 7}) { |*values, **kw| [values, kw] }
def capture(*values, **kw)
  [values, kw]
end
p YieldHash.one({a: 8}, &method(:capture))
p capture(a: 9)

# a parameter defaulting to nil that is given a Class elsewhere holds its nil as
# the nil class value: `x == nil` and `nil == x` test it, and `x&.then { }`
# skips its block for the nil. == answered false and the block ran on the nil.
def f(x = nil)
  [x == nil, x.nil?, x&.then { |y| y.name }, x&.name, nil == x, x != nil]
end
p f(String)
p f
x = String
x = nil if ARGV.size > 99
p x&.then { |y| y.name }

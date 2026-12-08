# spinel: int64
# Array#flatten on a boxed receiver with a depth typed Bignum: one in the
# word flattens that many levels, one past it is the depth's conversion
# RangeError (the boxed receiver took Hash#flatten's face and raised
# NoMethodError naming Array).
def any(x) = x
def pass(x) = x

def t
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

t { any([1, [2, [3]]]).flatten(pass(1)) }
t { any([[1, [2]], 3]).flatten(pass(9223372036854775807)) }
t { any([1]).flatten(pass(9223372036854775808)) }
t { any(["a", ["b"]]).flatten(pass(-9223372036854775809)) }
t { any([]).flatten(pass(0)) }

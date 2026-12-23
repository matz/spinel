def try
  p yield
rescue ArgumentError => x
  puts "ArgumentError: #{x.message}"
end
e = [2]
z = []
try { 1.bit_length(*[*e, 1]) }
try { 1.bit_length(*[*z]) }
try { 5.abs(*[*e]) }
try { 10.pow(*[*e]) }
try { 10.pow(*[*e, 7]) }
try { 10.pow(*[*z, 3]) }
try { [4, 5, 6].first(*[*z, 2]) }
try { [4, 5, 6].first(*[*e]) }
try { "ab".center(*[*z, 6]) }
try { "ab".center(*[6, *z]) }
try { {a: 1}.fetch(*[*z, :a]) }
try { {a: 1}.fetch(*[*z, :b, 0]) }
try { [1, 2, 3, 4].each_slice(*[*e]).to_a }
try { 7.clamp(*[*z, 1, 3]) }
try { 7.gcd(*[*e, *z]) }
def mine(a, b = 9) = [a, b]
try { mine(*[*e]) }
try { mine(*[*e, 1]) }
try { mine(*[*e, 1, 2]) }
h = {}
try { 1.bit_length(*[*z], **h) }
try { [3, 1].sort(*[*z], **h) }

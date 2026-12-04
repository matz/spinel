# A splat forwarded into Range#eql?: its element is boxed, and is eql?
# only as an Integer Range of the same ends, where the C did not compile.

def try
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

def same(t, *a) = t.eql?(*a)
try { same(1..4, 1..4) }
try { same(1..4, 1..5) }
try { same(1..4, 1...4) }
try { same(1..4) }

def same_fwd(t, *a, &b) = t.eql?(*a, &b)
try { same_fwd(1..4, 1..4) }
try { same_fwd(1..4, 1..4) { } }

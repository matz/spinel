# Array#rfind and permutation handed a block as `&b` (a method's own,
# maybe none), or a splat beside it: with a block, rfind answers the last
# element it accepts and permutation yields each one; without, both answer
# an Enumerator. Their blockless counts are checked only once the
# Enumerator runs, so a splat spreads by the block's counts.

def try
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

def rf(t, &b) = t.rfind(&b)
try { rf([3, 1, 2]).class }
try { rf([3, 1, 2]) { |x| x > 1 } }
try { rf([3, 1, 2]) { |x| x > 5 } }

def rfs(t, *a, &b) = t.rfind(*a, &b)
try { rfs([3, 1, 2]).class }
try { rfs([3, 1, 2]) { |x| x < 3 } }

def pm(t, *a, &b) = t.permutation(*a, &b)
try { pm([3, 1, 2]).to_a.size }
try { pm([3, 1, 2], 1).to_a }
try { pm([1, 2]) { |x| print x.inspect } }
try { pm([1, 2], 1) { |x| print x.inspect } }
try { pm([1, 2], 1, 2) { |x| x } }

def pm1(t, &b) = t.permutation(&b)
try { pm1([1, 2]).to_a }
try { pm1([1, 2]) { |x| print x.inspect } }

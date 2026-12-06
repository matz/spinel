# spinel: int64
# Array.new with a size past the largest Array is ArgumentError, raised
# before any memory is taken.
def pass(x) = x

def try
  p yield.size
rescue ArgumentError => e
  p e
end

[4611686018427387904, 9223372036854775807, 1152921504606846976].each do |n|
  try { Array.new(n) }
  try { Array.new(n, 0) }
  try { Array.new(n, 1.5) }
  try { Array.new(n) { |i| i } }
  try { Array.new(pass(n)) }
end
try { Array.new(pass(3)) }
try { Array.new(-1) }

# spinel: int64
# Array#* with a count whose result would pass the largest Array is
# ArgumentError, and an empty Array repeats nothing however large the count.
def pass(x) = x
def try
  p yield
rescue ArgumentError => e
  p e
end
n = 9223372036854775807
try { ([1, 2] * n).size }
try { (["x"] * n).size }
try { ([1.5] * n).size }
try { [] * n }
try { pass([1]) * pass(n) }
try { pass([]) * pass(n) }
try { a = [1, 2]; a *= n; a.size }
try { a = []; a *= n; a }
try { ([1, 2] * 2) }
try { [1] * 1152921504606846976 }
try { [1, 2] * 576460752303423488 }

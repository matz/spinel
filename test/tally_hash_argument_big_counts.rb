# spinel: int64
# The counts of a Hash given to tally: a negative Fixnum is refused, as CRuby does, and a negative Bignum counted on
def try
  p yield
rescue TypeError, RangeError => e
  puts "#{e.class}: #{e.message}"
end
try { [1].tally({1 => -1267650600228229401496703205376}) }
try { [1].tally({1 => 1267650600228229401496703205376}) }
try { [1].tally({1 => -4611686018427387904}) }
try { [1].tally({1 => -4611686018427387905}) }
try { [1].tally({1 => -2}) }

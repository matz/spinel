# A Hash held by a local spreads as its pairs, and is left as it is
def try
  p yield
rescue TypeError => e
  puts e.message
end
h = {1 => 2}
none = {}
try { [3, 1, 2].max(*h) }
try { [3, 1, 2].first(*h) }
try { [1, 2, 3].permutation(*h).to_a }
try { [3, 1, 2].max(*none) }
try { [1, 2, 3].permutation(*none).to_a.size }
try { [1, 1].tally(*none) }
p h, none

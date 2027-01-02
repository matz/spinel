# min_by(*a, &b) and max_by(*a, &b) from a method's own parameters: the count is the list's at run time, and
# without a block the answer is an Enumerator.
def least(t, *a, &b) = t.min_by(*a, &b)
def most(t, *a, &b) = t.max_by(*a, &b)
def try
  p yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

# one kind of receiver for each method, typed
def array_least(t, *a, &b) = t.min_by(*a, &b)
def range_most(t, *a, &b) = t.max_by(*a, &b)
def enum_least(t, *a, &b) = t.min_by(*a, &b)
def enum_most(t, *a, &b) = t.max_by(*a, &b)

try { array_least([3, 1, 2]) { |x| -x } }
try { array_least([3, 1, 2], 2) { |x| -x } }
try { array_least([3, 1, 2], nil) { |x| -x } }
try { array_least([3, 1, 2], 0) { |x| -x } }
try { array_least([3, 1, 2], -1) { |x| -x } }
try { array_least([3, 1, 2]).each { |x| -x } }
try { array_least([3, 1, 2], 2).each { |x| -x } }
try { array_least([3, 1, 2], 2).to_a }

try { range_most(1..4) { |x| x % 3 } }
try { range_most(1..4, 2) { |x| x % 3 } }
try { range_most(1..4).each { |x| x % 3 } }
try { range_most(1..4, 2).each { |x| x % 3 } }

# an Enumerator's takes the count too
try { enum_least([3, 1, 2].each) { |x| -x } }
try { enum_least([3, 1, 2].each, 2) { |x| -x } }
try { enum_most([3, 1, 2].each, 1) { |x| -x } }
try { enum_most([3, 1, 2].each, 2).each { |x| -x } }

# receivers of several classes
[[5, 7, 6], { 1 => 9, 2 => 8 }, 4..6, [8, 9].each].each do |t|
  try { least(t) { |x| x.to_s } }
  try { least(t, 1) { |x| x.to_s } }
  try { least(t, 2).each { |x| x.to_s } }
  try { most(t) { |x| x.to_s } }
  try { most(t, 1) { |x| x.to_s } }
  try { most(t, 2).each { |x| x.to_s } }
end

# the list is read, and the block given or not, for each call
counts = [[], [1], [2]]
counts.each { |a| try { [4, 6, 5].max_by(*a) { |x| x } } }
counts.each { |a| try { [4, 6, 5].min_by(*a).with_index { |x, i| -i } } }

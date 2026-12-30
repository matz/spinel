# A lazy chain over `x..3`, where only the run time knows what x is: a start
# that no walk can begin from raises what CRuby raises, ahead of the blocks.
def try
  p yield
rescue => e
  p [e.class, e.message]
end
[1.5, 2, "a", nil, :s, 4, 3.0].each do |x|
  try { (x..3).lazy.map { |y| y }.first(1) }
  try { (x..3).lazy.select { |y| y }.to_a }
  try { (x...3).lazy.map { |y| y * 2 }.each { |v| p v } }
  try { (x..).lazy.map { |y| y }.first(2) }
end
[2.5, 3].each { |y| try { (1..y).lazy.map { |v| v }.first(4) } }

def evens(from, to) = (from..to).lazy.select(&:even?).first(2)
try { evens(1, 9) }
try { evens(1.0, 9) }
try { evens(nil, 9) }

# where nothing is read, only a String or a Symbol beside an Integer end is
# wrong: no Range is made of those
[1, 1.5, nil, "a", :a].each do |x|
  try { (x..3).lazy.map { |v| v }.first(0) }
  try { (x...3).lazy.select { |v| v }.take(0).to_a }
  try { (x..3).lazy.map { |v| v }.take(1).first(1) }
end

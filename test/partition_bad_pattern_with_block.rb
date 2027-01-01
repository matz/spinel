# String#partition with an argument that is no pattern, and a block, on a
# receiver whose class only the run decides: CRuby's TypeError.
def try
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

mixed = ["a-b", [1, 2, 3], 5]
try { mixed[0].partition(3) { |v| true } }
try { mixed[0].partition(nil) { |v| true } }
try { mixed[0].partition(true) { |v| true } }
try { mixed[0].partition(:a) { |v| true } }
try { mixed[0].rpartition(3) { |v| true } }
try { mixed[0].partition("-") { |v| true } }
try { mixed[1].partition { |v| v > 1 } }
try { "a-b".partition(3) { |v| true } }

# a name computed at run time reaches the same arm
class First
  def go(o) = yield(o)
end

class Second
  def go(o) = o
end

pair = [First.new, Second.new]
p pair[0].send([:go].first, 3) { |v| v + 1 }
p pair[1].send([:go].first, 3) { |v| v + 1 }

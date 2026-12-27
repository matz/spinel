# find(ifnone) without a block answers an Enumerator whose each, however it is
# reached, answers what find with the block does: the element the block picks,
# or what ifnone answers when there is none.
rg = (1..4).find(proc { 0 })
p rg.each { |x| x > 9 }
p rg.send([:each, :itself][ARGV.size]) { |x| x.even? }
p rg.send([:each, :itself][ARGV.size]) { |x| x > 9 }

# held beside another value
held = [rg, [3, 4]]
held.each { |h| p h.each { |x| x > 2 } }

# the picked element may be nil or false, which is not a miss
calls = 0
odd = [nil, false, 3].find(-> { calls += 1; :none })
odd = [odd, [1]][ARGV.size]
p odd.each { |x| x.nil? }
p odd.each { |x| x == false }
p calls
p odd.each { |x| x == 7 }
p calls

# a Hash's pairs, an endless source, and a miss that raises
pairs = [{ a: 1, b: 2 }.find(-> { :no_pair }), 0][ARGV.size]
p pairs.each { |k, v| v == 2 }
p pairs.each { |k, v| v == 3 }
endless = [(1..).find(-> { 0 }), 0][ARGV.size]
p endless.each { |x| x * x > 50 }
strict = [[1, 2].detect(-> { raise ArgumentError, "no match" }), 0][ARGV.size]
begin
  strict.each { |x| x > 5 }
rescue ArgumentError => e
  puts e.message
end

# the walk can be left early, and the Enumerator still reads one at a time
p(held[0].each { |x| break x * 100 if x == 3 })
p held[0].next
p held[0].next
p held[0].size

# ifnone is any object with a call
class Fallback
  def call = :from_object
end
own = [[1, 2].find(Fallback.new), 0][ARGV.size]
p own.each { |x| x > 5 }
p own.each { |x| x > 1 }

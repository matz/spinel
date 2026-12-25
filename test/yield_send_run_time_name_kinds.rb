# a send by a run-time name on a yield whose blocks answer several kinds: each
# arm reads the value its own site gives, and the block runs once
def at0 = yield.__send__([:[], :itself][ARGV.size], 0)
$n = 0
p at0 { $n += 1; [3, 1] }
p at0 { $n += 1; [1.5] }
p at0 { { 0 => :a } }
p $n

def ends(k) = (yield(k)).reverse.public_send([:first, :size][ARGV.size])
p ends(2) { |n| [n, 5] }
p ends(3) { |_| ["a", "b"] }

# spinel: gc-stress
def keep(&b) = b

def spawned(xs) = xs.map { |x| Thread.new { x }.value }
def joined_later(xs) = xs.map { |x| Thread.new { x } }.map(&:value)
def kept(xs) = xs.map { |x| keep { x } }.map(&:call)
def pairs(xs) = xs.map { |k, v| keep { [k, v] } }.map(&:call)
def nested(xs) = xs.map { |(k, v)| keep { [k, v] } }.map(&:call)
def local(xs) = xs.map { |x; y| y = x; keep { y } }.map(&:call)
def fresh_local(xs) = xs.map { |x| y ||= x; y }

p spawned([1, 2]), spawned(1..2)
p joined_later([1, 2]), joined_later(1..2)
p kept([1, 2]), kept(1..2)
p pairs([[1, :a], [2, :b]]), pairs({ 1 => :a, 2 => :b })
p nested([[1, :a], [2, :b]]), nested({ 1 => :a, 2 => :b })
p local([1, 2]), local(1..2)
p fresh_local([1, 2]), fresh_local(1..2)

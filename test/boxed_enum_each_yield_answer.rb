# `y.yield` inside an Enumerator.new returns the each block's answer, also
# when the Enumerator is held boxed (a local that can be another kind):
# the boxed walk pulled the items and fed the generator nil
def mk(f) = f ? Enumerator.new { |y| [y.yield(1), y.yield(2)] } : 5
k = mk(true)
p k.each { |x| x * 10 }
p mk(true).each { |x| x + 1 }
k.each { |x| p x }
p mk(true).each { |x| s = x * 2; s + 100 }

def mk2(f) = f ? Enumerator.new { |y| [y.yield(1, 2), y << 3] } : 5
p mk2(true).each { |a, b| [a, b] }.first

# (a block with a `next` or a `break` keeps the walk it had)
p mk(true).each { |x| break x * 7 if x == 2; x }

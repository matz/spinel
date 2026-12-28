# `detect`, `collect` and `filter` are other names of find, map and select. A program's own method of the name
# takes the keywords beside a splat as keywords.
class Own
  def detect(*a, **k) = [:detect, a, k, block_given? ? yield(1) : nil]
  def collect(*a, k: 0) = [:collect, a, k]
end
def direct(x, list) = x.detect(*list, k: 1)
def sent(n, list) = Own.new.send(n, *list, k: 1)
def with_block(n, list, t) = Own.new.send(n, *list, k: 1, &t)
p direct(Own.new, []), direct(Own.new, [4])
%i[detect collect].each { |n| p sent(n, []), sent(n, [4, 5]) }
%i[detect].each { |n| p with_block(n, [], proc { |x| x }), with_block(n, [4], proc { |x| -x }) }

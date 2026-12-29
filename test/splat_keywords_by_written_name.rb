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

# a name the program's own alias made has no def of that name: the method it stands for is called
class Own
  def flat_map(*list) = list
  alias collect_concat flat_map
end
class Chain
  def mine(*list, k: 0) = [list, k]
  alias flat_map mine
  alias_method :collect_concat, :flat_map
end
class Side
  class << self
    def flat_map(*list, **opts) = [list, opts]
    alias collect_concat flat_map
  end
end
def sent(recv, name, list) = recv.send(name, *list)
[Own.new, Chain.new, Side].each do |recv|
  %i[collect_concat flat_map].each { |name| p sent(recv, name, [4, 5]), sent(recv, name, []) }
end
def keyed(recv, list) = recv.collect_concat(*list, k: 7)
p keyed(Chain.new, [1]), keyed(Side, [1, 2])

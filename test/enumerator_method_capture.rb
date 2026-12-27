# A Method taken of an Enumerator: a Range's blockless each is the Enumerator
# itself there, whatever name is taken, and the Method's owner, receiver and
# binding are the Enumerator's.
m = (1..3).each.method(:next)
p m.call, m.call
p m.name, m.owner, m.arity
p m.receiver.next
p (1..3).each.method(:map).owner
p (1..3).each.method(:map).call { |e| e * 2 }
p (1..3).each.method(:with_index).call(1).to_a
p (1..3).each.method(:peek).call
p (1..3).each.method(:class).call
p (1..3).each.method(:inspect).call
p (1..3).each.method(:next)

x = (1..3).each
p x.method(:size).owner, x.method(:first).owner, x.method(:class).owner
nx = x.method(:next)
p nx.receiver.equal?(x)
x = [9].each
p nx.call, x.next
p x.method(:rewind).unbind.bind(x).call.next

begin
  (1..3).each.method(:push)
rescue NameError => e
  p e.message, e.name
end
begin
  [1].each.method(:next).unbind.bind([1])
rescue TypeError => e
  p e.message
end

module Enumerable
  def second = drop(1).first
end
p (1..3).each.method(:second).call

# what every object answers is the Enumerator's own answer
p (1..3).each.is_a?(Enumerator), (1..3).each.is_a?(Array)
p (1..3).each.respond_to?(:next), (1..3).each.respond_to?(:push)
p (1..3).each == [1, 2, 3]
p (1..3).each.then { |e| [e.next, e.next] }
p (1..3).each.dup.next
p (1..3).each.instance_variables

# a Proc's own method binds to a Proc
pr = proc { 3 }
p pr.method(:call).unbind.bind(pr).call

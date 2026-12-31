# A receiverless send of a literal name is the plain call on self: in a class
# with an #each, one of Enumerable's methods walks it as a written call does.
class Walk
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def pub_part(n) = public_send(:partition) { |v| v > n }
  def group(n) = send(:group_by) { |v| v > n }
  def part(n) = send("partition") { |v| v > n }
  def least = send(:min_by) { |v| -v }
  def found(n) = send(:detect) { |v| v > n }
  def concat(n) = send(:collect_concat) { |v| [v, n] }
  def nested(n) = send(:send, :partition) { |v| v > n }
  def self_nested(n) = self.send(:send, :partition) { |v| v > n }
  def slices = send(:each_slice, 1) { |a| p a }
  def pairs = send(:each_cons, 2) { |a| p a }
  def indexed = each_with_index { |v, i| p [v, i] }
  def sent_indexed = send(:each_with_index) { |v, i| p [v, i] }
end
w = Walk.new
p w.pub_part(1)
p w.group(1)
p w.part(1)
p w.least
p w.found(1)
p w.concat(9)
p w.nested(1), w.self_nested(1)
p w.slices.class, w.pairs.class, w.indexed.class, w.sent_indexed.class
p w.indexed.equal?(w)

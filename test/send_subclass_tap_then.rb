# a subclass's own tap, then and yield_self: a call with a block on an object
# of the parent class runs the override where the object is the subclass's,
# written out or through send, and Kernel's method elsewhere
class Page
  def mine = tap { |x| :block }
  def next_one = self.then { 5 }
  def other = yield_self { 6 }
  def by_send(n) = send(n) { |x| :block }
end
class Home < Page
  def tap(t = 1) = yield(self)
  def then = :own
  def yield_self = :also
end
class Deeper < Home; end

[Home.new, Deeper.new].each do |x|
  p x.mine, x.next_one, x.other, x.by_send(:tap), x.by_send(:then)
end
y = Page.new
p y.mine.class, y.next_one, y.other, y.by_send(:tap).class, y.by_send(:then)

p Page.instance_methods(false).sort

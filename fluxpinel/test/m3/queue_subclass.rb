# an instance of a subclass of Thread::Queue or Thread::SizedQueue

class Q < Thread::Queue; end
q = Q.new
p q.class, q.is_a?(Thread::Queue), Thread::Queue === q, Q.ancestors.include?(Thread::Queue)
p q.push(1).equal?(q), (q << 2).equal?(q), q.enq(3).equal?(q)
p q.size, q.length, q.empty?, q.num_waiting, q.closed?
p q.pop, q.shift, q.deq, q.empty?
p q.pop(true) rescue p $!.class
p q.pop(timeout: 0)
p q.close.equal?(q), q.closed?, q.pop
p q.inspect.sub(/0x\h+/, "0x"), q.instance_variables
p q.respond_to?(:push), q.respond_to?(:pop), q.respond_to?(:nope)

# initialize with the items, and with super
q2 = Q.new([5, 6])
p q2.size, q2.pop

class Tagged < Thread::Queue
  attr_reader :tag
  def initialize(tag)
    super()
    @tag = tag
  end

  def push(x) = super(x * 2)
  alias_method :<<, :push

  def inspect = "#<Tagged #{@tag} #{size}>"
end
t = Tagged.new(:a)
t << 4
t.push(5)
p t.tag, t.size, t.pop, t.pop, t

# a SizedQueue subclass
class SQ < Thread::SizedQueue; end
s = SQ.new(2)
s << 1 << 2
p s.max, s.size
p s.pop
begin
  SQ.new
rescue ArgumentError => e
  p e.message
end

# a consumer thread
w = Q.new
th = Thread.new { r = []; while (x = w.pop); r << x; end; r }
3.times { |i| w << i }
w.close
p th.value

# a copy of a Queue subclass instance
class QCopy < Thread::Queue; end
q = QCopy.new
[:dup, :clone].each do |m|
  q.send(m)
rescue NoMethodError => e
  p [m, e.message]
end

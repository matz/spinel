# Accessors a method gives its own self: writes with an operator, a protected one, blocks, a subclass, boxed values,
# send, a copy, and the class, which has none of them.
class P
  attr_reader :log
  def initialize = @log = []
  def open(n)
    class << self
      attr_accessor :cur, :keys
      protected :keys
    end
    self.cur = n
    self.keys ||= []
    self.keys <<= n if false
    self.keys += [n]
    self.cur += 1
    self.cur ||= 9
    [cur, keys]
  end
  def same(o) = keys == o.keys
  def each_cur
    3.times { |i| self.cur = cur + i; yield cur }
  end
  def late
    if @log.empty?
      class << self
        attr_reader :log2
      end
      @log2 = :two
    end
    respond_to?(:log2)
  end
end
class Q < P
  def cur2 = cur
  def initialize
    super
    open(10)
  end
end
a, b = P.new, P.new
p a.open(1), a.open(2), b.respond_to?(:cur), a.respond_to?(:cur)
b.open(5)
p a.same(a)
begin
  a.same(b)
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
begin
  a.keys
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end
a.each_cur { |x| p x }
q = Q.new
p q.cur2, q.cur, q.open(3), q.late, a.late, b.respond_to?(:log2)
p [a, q].map(&:cur), [a, q, 3].map { |x| x.respond_to?(:cur) }
p a.send(:cur=, 40), a.public_send(:cur), a.__send__("cur"), a.send(:keys)
p a.instance_variables.sort, a.frozen?, a == a.dup, a.method(:cur).call
z = [a, b].find { |x| x.cur == 40 }
p z.equal?(a), a.then { _1.cur }, a.tap { |x| x.cur = 1 }.cur
m = q.clone
m.cur = 77
p q.cur, m.cur, q.dup.respond_to?(:cur)
c = P.new.freeze
begin
  c.open(1)
rescue => e
  puts e.class, e.message.sub(/0x\h+.*/, "XX")
end
h = { a => 1 }
p h[a], h.key?(b), a.hash == a.hash, a.eql?(a)
case a
when Q then p 1
when P then p 2
end
p a.is_a?(P), P === q, q.class.superclass, Q.instance_methods(false).sort, a.class == P, a.instance_of?(P)
p defined?(a.cur), defined?(P.new.cur)
x = P.new
begin
  x.cur = 3
rescue NoMethodError => e
  puts e.message, e.name.inspect, e.receiver.equal?(x)
end
p (x&.cur rescue 5)
p P.method_defined?(:cur), P.instance_methods.include?(:cur)
class Sized
  def on
    class << self; attr_accessor :size; end
    self.size = 3
    size
  end
end
sz = Sized.new
p sz.on
p [sz, 1].first.size

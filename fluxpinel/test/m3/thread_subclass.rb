# An instance of a subclass of Thread
def t(l)
  r = begin
    yield
  rescue StandardError, NotImplementedError => e
    [e.class, e.message]
  end
  puts "#{l}: #{r.inspect}"
end
class T1 < Thread; end
class T2 < Thread; def initialize(x) = (@x = x; super() { @x * 2 }); attr_reader :x; def dbl = value + 1; end
class T3 < Thread; def initialize(*a, &b) = super; end
class T4 < Thread; def initialize = nil; end
class T5 < Thread; def run2 = :r; def self.make = new { :made }; end
t(1) { x = T1.new { 5 }; [x.value, x.class, x.is_a?(Thread), x.is_a?(T1), T1 === x] }
t(2) { x = T2.new(4); [x.value, x.x, x.dbl, x.class] }
t(3) { x = T3.new(1, 2) { |a, b| a + b }; x.value }
t(4) { T4.new }
t(5) { [T5.make.value, T5.new { }.run2] }
t(6) { T1.new { Thread.current.class }.value }
t(7) { T1.start { 1 }.class }
t(8) { T1.fork(2) { |x| x }.value }
t(9) { x = T1.new { sleep }; Thread.pass until x.stop?; r = Thread.list.include?(x); x.kill; x.join; [r, x.alive?] }
t(10) { x = T1.new { Thread.current[:a] = 1; Thread.current[:a] }; [x.value, x[:a]] }
t(11) { T1.new }
t(12) { x = T2.new(3); x.join.equal?(x) }
t(13) { x = T1.new { Thread.current }; x.value.equal?(x) }
t(14) { Class.new(Thread) { def hi = :hi }.new { }.hi }
t(15) { x = T1.new { raise "z" }; x.report_on_exception = false; (x.value rescue $!.message) }
t(17) { T1.current.class }
t(18) { x = T1.new { sleep }; Thread.pass until x.stop?; T1.kill(x); x.join; x.status }
t(19) { x = T1.new { Thread.stop; :up }; Thread.pass until x.stop?; x.run; x.value }
t(20) { x = T1.new { sleep }; Thread.pass until x.stop?; x.raise(ArgumentError, "q"); x.report_on_exception = false; (x.join rescue $!.class) }
t(21) { x = T1.new { }; x.join; x.dup }
t(22) { T1.allocate.class }
class T6 < Thread; def initialize; super { 1 }; begin; super { 2 }; rescue ThreadError => e; $twice = e.message[0, 26]; end; end; end
t(26) { m = Mutex.new; x = T1.new { m.synchronize { m.owned? } }; x.value }
t(27) { q = Queue.new; x = T1.new { q.pop }; q << 5; x.join(5).equal?(x) && x.value }
t(28) { x = T1.new { Fiber.new { Thread.current.class }.resume }; x.value }
t(29) { x = T1.new { }; [x.respond_to?(:join), x.respond_to?(:value), x == x, x.eql?(x), { x => 1 }[x], x.hash == x.hash] }
t(30) { class T7 < Thread; def join(*) = (super; :mine); def value = [super]; end; x = T7.new { 3 }; [x.join, x.value] }
t(31) { x = T1.new { Thread.current.thread_variable_set(:v, 1); Thread.current.thread_variable_get(:v) }; [x.value, x.thread_variable?(:v)] }
t(32) { x = T1.new { throw :nope }; x.report_on_exception = false; (x.join rescue $!.class) }
t(35) { [T1.instance_method(:join).owner, T1.new { }.method(:value).owner, T1.superclass] }
t(36) { x = T1.new { 1 }; x.join; case x when Thread then :th end }
t(37) { x = T1.new { }; def x.sing = 9; x.sing }
t(38) { a = Array.new(20) { |i| T1.new(i) { |j| Thread.pass; [Thread.current.class, j] } }; a.map(&:value).uniq.size }
t(39) { x = T1.new { }; [x.inspect, x.to_s].map { |s| s[/\A#<T1:0x\h+ /].nil? } }
t(40) { x = T1.new { }; x.name = "nn"; [x.name, x.instance_variables] }
t(41) { [T6.new.value, $twice] }
class W9 < Thread; end
class F9 < Fiber; end
t(50) { x = W9.new { sleep }; Thread.pass until x.stop?; [x.inspect, x.to_s, "#{x}", [x].inspect[1..-2], "%p" % [x], "%s" % x].map { |s| s[/#<W9:0x\h+ .*sleep>/] == s }.tap { x.kill } }
t(51) { f = F9.new { }; [f.inspect, [f].inspect[1..-2], "%p" % [f]].map { |s| s[/#<F9:0x\h+ .*\(created\)>/] == s } }
# an own to_s or inspect, in the class, a module or the singleton class
module Tx; def to_s = "MT"; def inspect = "MI"; end
class F8 < Fiber; def inspect = "CI"; end
[W9.new { }, F9.new { }, F8.new { }].each_with_index do |x, i|
  t(52 + i) { ["#{x}", "%p" % [x], [x].inspect, "%s" % x].map { |s| s.gsub(/#<.*>/, "text") } }
  def x.inspect = "SI"
  t(55 + i) { ["#{x}", "%p" % [x], [x].inspect].map { |s| s.gsub(/#<.*>/, "text") } }
  def x.to_s = "ST"
  t(58 + i) { ["#{x}", [x].join, "%s" % x, "%p" % [x]] }
end
x = F9.new { }
x.extend(Tx)
t(61) { ["#{x}", [x].inspect] }
p x
puts x

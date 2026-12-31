# self in the block of an instance_eval on a builtin's object is that object in a method too, where the block's
# instance variables or parameters keep it from being written in place.
class M
  def initialize = @k = 1
  def name = "m"
  def self.make = 5.instance_eval { |s, t = 1| [self, s, t, to_s] }
  def self.klass = String.instance_eval { |s, t = name| [self, s, t] }
  def body = 5.instance_eval { |s, t = 1| p self, to_s, succ, t }
  def default = 5.instance_eval { |s, t = to_s, *u, w: succ| p s, t, u, w }
  def ivar = "ab".instance_eval { [self, size, @k] }
  def exec = "ab".instance_exec(1) { |a, b = size, *c, d| [a, b, c, d, upcase, self] }
  def class_recv = String.instance_eval { |s, t = name| [self, s, t] }
  def variable(k) = k.instance_eval { |s, t = name| [self, s, t] }
  def nested = 5.instance_eval { |s, t = 1| "x".instance_eval { |u, v = size| [self, u, v, s, t] } }
  def own = instance_eval { |s, t = name| [t, @k, s.equal?(self)] }
  def in_block = [1, "x"].map { |o| o.instance_eval { |s, t = to_s| [self, t, @k] } }
  def in_proc = -> { 5.instance_eval { |s, t = succ| [self, t] } }.call
  def in_thread = Thread.new { 5.instance_eval { |s, t = succ| [self, t] } }.value
  def after = [5.instance_eval { |s, t = 1| s + t + self }, name, self.name]
end

m = M.new
p M.make, M.klass
m.body
m.default
p m.ivar, m.exec, m.class_recv, m.variable(M), m.variable(Integer), m.nested, m.own
p m.in_block, m.in_proc, m.in_thread, m.after

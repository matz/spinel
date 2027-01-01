# A clone has the accessors a method's `class << self` gave the object, under a
# builtin, a Struct, an exception and with a module's method, and a dup has not.
class S < Array
  attr_reader :seen
  def size_on
    class << self
      attr_accessor :size
    end
    @size = 40
    self
  end
  def initialize_copy(o)
    super
    @seen = size
  end
end
class T < S
  def initialize_clone(o, freeze: nil)
    super(o)
    push 9
  end
end
a = S.new([1, 2]).size_on
p a.clone.size, a.clone.seen, a.dup.size, a.dup.seen, a.clone
t = T.new([1, 2])
p t.clone.size, t.size_on.clone.size, t.clone, t.dup.size
c = t.clone
c.push 1
p c.length, t.size
class St < Struct.new(:q)
  def on
    class << self
      attr_accessor :q
    end
    @q = "own"
    self
  end
end
s = St.new(3)
p s.on.q, s.clone.q, s.dup.q, s.clone(freeze: true).frozen?
class P
  attr_reader :log
  def initialize_clone(o)
    super
    @log = "P"
  end
end
module Mk
  def label = "mod"
  def on
    class << self
      attr_reader :label
    end
    @label = "one"
    self
  end
end
class Q < P; include Mk; end
class R2
  include Mk
  attr_reader :fz
  def initialize_clone(o, freeze: nil)
    @fz = freeze
    super
  end
end
q = Q.new
p q.clone.label, q.on.clone.label, q.clone.log, q.dup.label
r = R2.new
p r.clone.label, r.on.clone.label, r.clone(freeze: true).fz, r.clone(freeze: true).label, r.clone(freeze: true).frozen?
x = [q, r, 1]
p x[0].clone.label, x[1].clone.label, x[1].clone(freeze: false).fz, x[1].dup.label
class E1 < StandardError
  def label = "old"
  def go
    class << self
      attr_reader :label
      private
      attr_writer :label
    end
    @label = "new"
    self
  end
  def set(v)
    self.label = v
    self
  end
  def label=(v)
    @other = v
  end
end
e = E1.new("m")
p e.set("x").label
e.go
p e.label, e.set("y").label, e.clone.label, e.dup.label
class M1
  def initialize_clone(o, freeze: nil)
    super
    @seen = [label, o.label]
  end
  attr_reader :seen
end
module Mk3
  def label = "mod"
  def on
    class << self
      attr_reader :label
    end
    @label = "one"
    self
  end
end
class U1; include Mk3; end
class U2 < Array; include Mk3; end
[U1.new, U2.new([1])].each do |u|
  p u.label, u.on.label, u.clone.label, u.dup.label, u.clone.clone.label
end

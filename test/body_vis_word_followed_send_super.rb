# Body visibility words and non-public defs in a class method that calls a
# literal send/public_send or a followable super still apply when the body runs,
# while opaque calls (dynamic send, yielding super, non-symbol &proc) stay barred.
class Helper
  def self.ping = :pong
end

class A
  def a_m = :a_m
  def self.lock
    Helper.send(:ping)
    private :a_m
  end
end

a = A.new
p [:a_before, a.respond_to?(:a_m), a.a_m]
A.lock
p [:a_after, a.respond_to?(:a_m), a.respond_to?(:a_m, true), (a.a_m rescue :private)]

class B
  def self.make
    Helper.public_send(:ping)
    private def secret = :b_secret
  end
  def call_secret = secret
end

b = B.new
p [:b_before, b.respond_to?(:secret, true), (b.call_secret rescue :absent)]
B.make
p [:b_after, b.respond_to?(:secret), b.respond_to?(:secret, true), (b.secret rescue :private), b.call_secret]

class Base
  def self.setup = :base
end

# Two sibling subclasses sharing the same `setup` name with `super`, with the
# first called before the second is opened.
class Sub < Base
  def s_m = :sub_m
  def self.setup
    super
    private :s_m
  end
end

s = Sub.new
p [:s_before, s.respond_to?(:s_m), s.s_m]
Sub.setup
p [:s_after, s.respond_to?(:s_m), s.respond_to?(:s_m, true), (s.s_m rescue :private)]

class Sub2 < Base
  def self.setup
    super
    private def hidden = :sub2_hidden
  end
  def reveal = hidden
end

s2 = Sub2.new
p [:s2_before, s2.respond_to?(:hidden, true), (s2.reveal rescue :absent)]
Sub2.setup
p [:s2_after, s2.respond_to?(:hidden), s2.respond_to?(:hidden, true), (s2.hidden rescue :private), s2.reveal]

class Chained
  def c_m = :c_m
  def self.lock
    Helper.send(:public_send, :ping)
    private :c_m
  end
end

c = Chained.new
p [:c_before, c.respond_to?(:c_m), c.c_m]
Chained.lock
p [:c_after, c.respond_to?(:c_m), c.respond_to?(:c_m, true), (c.c_m rescue :private)]

# Super into a yielding base method must stay barred (cannot inspect caller block).
class YieldBase
  def self.run_y
    yield if block_given?
  end
end

class YieldSub < YieldBase
  def y_m = :y_ok
  def self.run_y
    super
    private :y_m
  end
  def call_y = y_m
end

YieldSub.run_y { :blk }
p [:yield_super, YieldSub.new.call_y, YieldSub.new.respond_to?(:y_m, true)]

# Passing a non-symbol &proc through literal send stays barred cleanly.
P_CALL = proc { |x| x }
class ProcSend
  def p_m = :p_ok
  def self.run_p
    [1].send(:each, &P_CALL)
    private :p_m
  end
  def call_p = p_m
end

ProcSend.run_p
p [:proc_send, ProcSend.new.call_p, ProcSend.new.respond_to?(:p_m, true)]

# Class method super reaching Object.setup and instance_eval def super.
class Object
  def self.obj_super_setup
    def from_obj_super = :from_obj
  end
end

class ObjSuperSub < Object
  def self.obj_super_setup
    super
  end
end

ObjSuperSub.obj_super_setup
p [:obj_super, ObjSuperSub.new.respond_to?(:from_obj_super)]

class IevalBase
  def self.ie_setup
    def from_ieval_base = :from_ie
  end
end

class IevalSub < IevalBase; end
IevalSub.instance_eval do
  def ie_setup
    super
  end
end

IevalSub.ie_setup
p [:ieval_super, IevalSub.new.respond_to?(:from_ieval_base)]

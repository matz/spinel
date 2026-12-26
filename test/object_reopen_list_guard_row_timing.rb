# A reopened builtin's method that Spinel keeps in Object's table stays that
# builtin's only. A builtin row's method stays listed when a reopened Object
# method of the name has not run. A list in a class method does not show a
# reopened Object's method before its def runs.
class Regexp
  def only_rx; 1; end
end

class Plain; end
p Plain.method_defined?(:only_rx)
p Plain.instance_methods.include?(:only_rx)
p(/a/.only_rx)

class Object
  def size; 0; end if ARGV.size > 5
end

class S < Struct.new(:a); end
p S.instance_methods.include?(:size)
p S.public_instance_methods.include?(:size)

class Probe
  def self.probe
    instance_methods.include?(:late)
  end
end
p Probe.probe

class Object
  def late; end
end

class Q; end
def q_list; Q.instance_methods.include?(:late_q); end
q_pub = -> { Q.public_instance_methods.include?(:late_q) }
p q_list
p q_pub.call
2.times { p Q.instance_methods.include?(:late_q) }

class Object
  def late_q; end
  def length; 0; end if ARGV.size > 5
end
p Q.instance_methods.include?(:length)
p Q.new.methods.include?(:length)

class R
  def rr = respond_to?(:late_r)
end
def r_defined; R.method_defined?(:late_r); end
p r_defined
class Object
  def late_r; end
end

class Object
  def initialize_copy(x); end
  public :initialize_copy
end
SC = Struct.new(:a)
p SC.public_instance_methods.include?(:initialize_copy)
p SC.instance_methods.include?(:initialize_copy)

# A reopened builtin keeps its own row of the name: Complex undefines Object's i.
class Object; def i; end; def zz; end; end
class Complex; def self.probe; end; end
p Complex.method_defined?(:i), Complex.method_defined?(:zz)
p Complex.instance_methods.include?(:i), Complex.instance_methods.include?(:zz)

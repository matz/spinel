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

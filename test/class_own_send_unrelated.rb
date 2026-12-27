# An unrelated class's harmless `send` must not suppress a forwarded definer
# when a Kernel-extended class dispatches through `__send__(:send, ...)`.
class UnrelatedSend
  def self.send(*names) = names
end

class Forwarded
  extend Kernel
  def self.redefine
    define_method(:m) { :made }
    :ok
  end
  def m = :old
end

p Forwarded.new.m
Forwarded.__send__(:send, :redefine)
p Forwarded.new.m

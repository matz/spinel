# The receiver of a miss in a Class.new method is the object the method
# runs on. Naming its class later changes the message, not the receiver.
k = Class.new do
  def probe
    missing((p :first; "x".upcase), (p :second; 8))
  rescue NoMethodError => e
    p e.name, e.args, e.receiver.equal?(self)
    p e.message.gsub(/0x\h+/, "X")
  end

  def self.probe
    missing()
  rescue NoMethodError => e
    p e.args, e.receiver.equal?(self)
    p e.message.gsub(/0x\h+/, "X")
  end
end
obj = k.new
obj.probe
k.probe
Named = k
obj.probe
Named.probe

# The self of this block is nil, even inside a Class.new method.
other = Class.new do
  def probe
    nil.instance_eval do
      missing(3)
    rescue NameError => e
      p e.class
    end
  end
end
other.new.probe

single = Class.new do
  def probe
    missing(1)
  rescue NoMethodError => e
    p e.args, e.receiver.equal?(self)
    p e.message.gsub(/0x\h+/, "X")
  end
end
v = single.new
def v.foo = 42
v.probe

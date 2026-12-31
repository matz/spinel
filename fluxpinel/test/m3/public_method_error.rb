class Parent
  private def hidden = :private
  protected def shielded = :protected
end
class Child < Parent
  def self.hidden = :class
  private_class_method :hidden
end

def check(receiver, name, owner)
  receiver.public_method(name)
rescue NameError => e
  p [e.message, e.name, e.receiver == owner]
end

child = Child.new
check(child, :hidden, Child)
check(child, "shielded", Child)
check(child, :absent, Child)
check(Child, :hidden, Child.singleton_class)
p child.method(:hidden).call, child.method(:shielded).call
def child.secret = :secret
child.singleton_class.send(:private, :secret)
begin
  child.public_method(:secret)
rescue NameError => e
  p [e.name, e.receiver == child.singleton_class, e.message.end_with?("is private")]
end

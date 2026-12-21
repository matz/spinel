class Parent
  def m = :parent
end
class Child < Parent
  def m = :child
  def self.drop
    remove_method :m
    nil
  end
  def self.hide
    undef_method :m
    nil
  end
end

klass = ARGV.empty? ? Child : Parent
capture = -> { klass.instance_method(:m) }
original = capture.call
p original.owner
Child.drop
p capture.call.owner
Child.hide
begin
  p capture.call.owner
rescue NameError => e
  p e.name, e.receiver
end
p original.bind_call(Child.new)

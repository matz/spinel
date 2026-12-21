# The boxed send adds its super_method arm after load history is recorded.
name = (ARGV[0] || "super_method").to_sym
class Parent
  def read = :old
end
class Child < Parent
  def read = :child
end
o = Child.new
o = 1 unless ARGV.empty?
m = o.method(:read)
p [m].first.public_send(name).call
class Parent
  def read = :new
end
p [m].first.public_send(name).call

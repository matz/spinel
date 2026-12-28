# A visibility word with a class as its receiver, in a `begin` or under a
# `rescue` modifier: it hides a method no call has met yet, and raises
# NameError for a name the class has no method of.
class K
  def self.a = 1
  def self.b = 2
end
begin
  K.private_class_method(:a)
rescue NameError
  puts "not reached"
end
class K2
  def c = 3
end
begin
  K2.send(:private, :c)
ensure
  puts "ensure"
end
begin
  K.a
rescue NoMethodError => e
  puts e.message
end
begin
  K2.new.c
rescue NoMethodError => e
  puts e.message
end
p K.b

begin
  K.private_class_method(:absent)
rescue NameError => e
  puts e.message
  p e.name
end
begin
  K.send(:private_class_method, "gone")
rescue NameError => e
  puts e.message
end
begin
  K.public_class_method(:nowhere)
rescue NameError => e
  puts e.message
end
begin
  K.send(:private, :nothing)
rescue NameError => e
  puts e.message
end
K.private_class_method(:lost) rescue puts($!.message)
x = (K.private_class_method(:missing) rescue 5)
p x

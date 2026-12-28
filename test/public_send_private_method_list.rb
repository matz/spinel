# public_send of a method list the program made private raises on self too, and send reaches it
class Object; private :methods; end
class A
  def list = self.public_send(:methods)
end
begin
  p A.new.list.class
rescue NoMethodError => e
  puts e.message
end
p A.new.send(:methods).class

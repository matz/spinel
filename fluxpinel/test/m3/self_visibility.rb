c = Class.new
c.module_eval("self.private; def a; 1; end; self.public; def b; 2; end; self.protected; def d; 3; end")
p c.new.respond_to?(:a), c.new.respond_to?(:b), c.new.respond_to?(:d)
p c.private_instance_methods(false), c.protected_instance_methods(false)

class X
  self.private
  def street; 1; end
  def town; street; end
  self.public
  def open; town; end
  self.protected
  def prot; 4; end
  self.private :open
end
x = X.new
p x.respond_to?(:street), x.respond_to?(:open), x.respond_to?(:prot)
p X.send(:new).send(:open)
begin
  x.street
rescue NoMethodError => e
  puts e.message
end

class Y
  def m1; 1; end
  def m2; 2; end
  self.private :m1
  self.public
  def m3; 3; end
end
p Y.new.respond_to?(:m1), Y.new.respond_to?(:m2), Y.new.respond_to?(:m3)

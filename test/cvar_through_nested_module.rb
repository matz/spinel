# A class variable of a module is found through a module that includes it

module Base
  @@count = 1
  def bump = @@count += 1
end

module Middle
  include Base
  @@name = "middle"
  def read = @@count
end

class Owner
  include Middle
  def own_read = @@count
end

class Child < Owner; end

[:@@count, :@@name, :@@other].each do |n|
  p Child.class_variable_defined?(n), Owner.class_variable_defined?(n)
  p Middle.class_variable_defined?(n), Base.class_variable_defined?(n)
end
p Owner.class_variable_defined?(:@@count), Child.class_variable_get(:@@count)

Owner.class_variable_set(:@@count, 9)
p Base.class_variable_get(:@@count), Child.class_variable_get(:@@count)
p Owner.new.bump, Child.new.read, Owner.new.own_read
p Child.class_variables.sort, Middle.class_variables.sort

Child.class_variable_set(:@@name, "child")
p Middle.class_variable_get(:@@name), Child.class_variable_get(:@@name)

class Extender
  extend Middle
end
p Extender.class_variable_defined?(:@@count)
begin
  Extender.class_variable_get(:@@count)
rescue NameError => e
  puts e.message
end

Owner.class_variable_set(:@@fresh, 1)
p Owner.class_variable_get(:@@fresh), Base.class_variable_defined?(:@@fresh)

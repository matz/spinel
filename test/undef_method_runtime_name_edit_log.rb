# An undef_method a class method runs on its own class, with a name the
# run gives, takes the method away from the class and the classes under
# it: method_defined? answers false there, a subclass's own definition
# still answers, and a name no method has raises NameError.
class Base
  def self.drop(name) = undef_method(name)
  def self.has?(name) = method_defined?(name)
  def alpha = 1
  def beta = 2
  def delta = 3
end
class Kid < Base
  def beta = 4
end

names = [:alpha, "beta", :delta, :miss]
p names.first(3).map { |n| [Base.has?(n), Kid.has?(n)] }
Base.drop(names[0])
Base.drop(names[1])
p names.first(3).map { |n| [Base.has?(n), Kid.has?(n)] }
Base.drop(names[2])
p names.first(3).map { |n| [Base.has?(n), Kid.has?(n)] }
begin
  Base.drop(names[2])
rescue NameError => e
  puts e.message
end
begin
  Base.drop(names[3])
rescue NameError => e
  puts e.message
end

# spinel: not-cruby -- the computed-name check raises NotImplementedError; a program's own String#== does not pass it
class String
  def ==(other) = false
end
module Concern
  def append_features(base)
    super
    base.class_eval(&@block) if instance_variable_defined?(:@block)
  end
  def included(base = nil, &block)
    @block = block if base.nil?
  end
end
module Greeter
  extend Concern
  included { def hi = :hi }
end
class Person
  include Greeter
end
def set_on(o, n, v) = o.instance_variable_set(n, v)
set_on(Object.new, "@a", 1)
set_on(Greeter, "@zz", 2)
p Person.new.hi, Greeter.instance_variable_get(:@zz)
["@block"].each do |name|
  begin
    set_on(Greeter, name, 3)
  rescue NotImplementedError
    puts "#{name}: raised"
  end
end

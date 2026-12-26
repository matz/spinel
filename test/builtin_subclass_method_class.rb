# A Method of Kernel#class taken on an instance of a builtin's subclass
# answers the subclass, as the direct call does, and so do the instance
# variable readers taken the same way.
class Opts < Hash
end

class MyStr < String
end

class MyArr < Array
end

o = Opts.new
p o.method(:class).call, o.class
p MyStr.new("x").method(:class).call
p MyArr.new.method(:class).call
p o.method(:class).owner

o.instance_variable_set(:@x, 1)
p o.method(:instance_variable_get).call(:@x)
p o.method(:instance_variable_defined?).call(:@x)
p o.method(:instance_variables).call
p o.method(:remove_instance_variable).call(:@x), o.instance_variables

class SuperClass < Hash
  def class = super
end

p SuperClass.new.class

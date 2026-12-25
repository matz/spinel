# `remove_instance_variable` of a name read at run time takes the variable
# away: on a typed receiver, on self, through send, and on a receiver that
# may be one of several classes.
class Typed
  def initialize
    @a = 1
    @b = "two"
  end
  attr_reader :a
  def drop(name) = remove_instance_variable(name)
end

name = ["@a"].sample
typed = Typed.new
p typed.remove_instance_variable(name), typed.instance_variables
p defined?(typed.a), typed.instance_variable_defined?(:@a), typed.instance_variable_defined?(:@b)

own = Typed.new
p own.drop(name.to_sym), own.instance_variables
sent = Typed.new
p sent.send(:remove_instance_variable, name), sent.instance_variables

class Other
  def initialize
    @a = :three
    @c = [4]
  end
end

[Typed.new, Other.new].each do |boxed|
  p boxed.remove_instance_variable(name), boxed.instance_variables
  begin
    boxed.remove_instance_variable(name)
  rescue NameError => e
    p e.message.sub(/ for .*/, "")
  end
  begin
    boxed.remove_instance_variable(["plain"].sample)
  rescue NameError => e
    p e.message.sub(/ for .*/, "")
  end
end

[Typed.new.freeze, Other.new].each do |boxed|
  boxed.remove_instance_variable(name)
  p boxed.instance_variables
rescue FrozenError
  puts "frozen"
end

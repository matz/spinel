module Program
  PROGRAM_NAME = "prog"

  def greet
    "hi"
  end
end

class Holder
  def initialize(target)
    @target = target
  end

  def own_methods
    @target.instance_methods(false)
  end

  def has_name?
    @target.respond_to?(:const_defined?) && @target.const_defined?(:PROGRAM_NAME)
  end
end

h1 = Holder.new(Program)
h2 = Holder.new(123)
p h1.own_methods
p h1.has_name?
p h2.has_name?

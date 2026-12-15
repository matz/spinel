# Mutating a String ivar read through Object#method or yield.instance_variable_get
class Object
  def append_bang
    @s << "!"
  end
end

class Holder
  def initialize
    @s = +"hi"
  end
  def s = @s
end

h1 = Holder.new
h1.append_bang
puts h1.s

def mutate_yield
  yield.instance_variable_get(:@s) << "?"
end

h2 = Holder.new
p_val = [h2, 1][0]
mutate_yield { p_val }
puts h2.s

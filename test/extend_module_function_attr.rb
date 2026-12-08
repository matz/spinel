# Named module_function on an attr_reader must preserve the captured accessor on
# the module's singleton side even when the module is extended into a class.
module M
  @x = 7
  attr_reader :x
  module_function :x
end

class C
  extend M
end

p M.x

module M2
  @y = 11
  attr_reader :y
  module_function :y

  def y
    99
  end
end

class C2
  extend M2
end

p M2.y
p C2.y

# An instance variable of a `class << self` body is the singleton class's own,
# apart from the class's, and a reopening of the body shares it.
class K
  class << self
    @a = 1
    @a += 2
    @b ||= "x"
    p @a, @b, @c
    def get = @a
  end
  @a = :k
  class << self
    p @a
  end
  p get
end
class << K
  p @a
  x, @m = 1, 2
  p x, @m
  [3].each { |v| @a = v }
  p @a
  begin
    p @a + @m
  end
  p [@n = 4], @n
end
p K.get

class J
end
class << J
  @iv = 9
end
class << J
  @s = "s"
  p @s
rescue TypeError
  p :no
end

module M
  class << self
    [@t = 5]
  rescue TypeError
  end
  class << self
    p @t
  end
end

# Each body reads the variable of its own singleton class: a class of the same
# name in another module, a block of Class.new and a nested body are apart.
module Outer
  class Outer
    class << self
      p @y
      @y = 2
    end
  end
  class << self
    p @y
  end
end
class Ap
  class << self
    @z = 2
    class << self
      p @z
    end
  end
  C = Class.new do
    class << self
      p @z
    end
  end
end

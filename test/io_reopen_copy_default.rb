# spinel: gc-stress
class Copy
  def initialize_copy(other, flag = block_given?, &b)
    @saved = b
    p flag
  end
end

class Implicit
  def initialize
    @name = "copy"
  end
  def initialize_copy(other, flag = block_given?, name = (p :default; @name), echo = name)
    p flag, echo
  end
end

class IO
  def probe(x = Copy.new.dup, y = Copy.new.clone, z = Implicit.new.dup, flag = block_given?)
    yield flag
  end
end
STDOUT.probe { |n| p n }
[Implicit.new, 1][0].clone

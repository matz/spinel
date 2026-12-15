# spinel: gc-stress
class Copy
  def initialize_copy(other, flag = block_given?, &b)
    @saved = b
    p flag
  end
end
class IO
  def probe(x = Copy.new.dup, y = Copy.new.clone, flag = block_given?)
    yield flag
  end
end
STDOUT.probe { |n| p n }

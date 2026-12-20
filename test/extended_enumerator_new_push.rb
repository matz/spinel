module Factory
  def new
    a = []
    yield a
    a
  end
end

class Enumerator
  extend Factory
end

xs = [1]
p Enumerator.new { |y| y.<<(*xs, &(p :arg; nil)) }

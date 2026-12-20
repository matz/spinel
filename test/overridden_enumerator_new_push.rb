class Enumerator
  def self.new
    a = []
    yield a
    a
  end
end

p Enumerator.new { |y| y.<<(k: 1) }
p Enumerator.new { |y| y.<<(1, &(p :arg; nil)) }
xs = [2]
p Enumerator.new { |y| f = -> { y.<<(*xs) }; f.call }

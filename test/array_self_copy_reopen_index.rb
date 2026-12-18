class Array
  def [](i) = "x"
end

class Re1
  def initialize
    @a = []
  end

  def run
    @a.push(1)
    @a.push(@a[0])
    @a
  end
end

p Re1.new.run

class Splat
  def initialize
    @a = []
  end

  def run
    @a.push(1)
    @a.push(@a[*[0, 1]])
    @a
  end
end

p Splat.new.run

class Idx
  def initialize
    @a = []
  end

  def add(v)
    @a.push(v)
  end

  def copy(i)
    @a.push(@a[i])
  end

  def all
    @a
  end
end

x = Idx.new
x.add(1)
x.add(2)
x.copy(0)
x.copy(0..1)
p x.all

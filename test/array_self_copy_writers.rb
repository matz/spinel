class Unshift
  def initialize
    @a = []
  end

  def run
    @a.push(1)
    @a.unshift("x")
    @a.push(@a[0])
    @a
  end
end

p Unshift.new.run

class UnshiftOnly
  def initialize
    @b = []
  end

  def run
    @b.push(1)
    @b.unshift("x")
    @b
  end
end

p UnshiftOnly.new.run

class Insert
  def initialize
    @c = []
  end

  def run
    @c.push(1)
    @c.insert(1, "x")
    @c.push(@c[1])
    @c
  end
end

p Insert.new.run

class Concat
  def initialize
    @d = []
  end

  def run
    @d.push(1)
    @d.concat(["x"])
    @d.push(@d[1])
    @d
  end
end

p Concat.new.run

class Prepend
  def initialize
    @e = []
  end

  def run
    @e.push(1)
    @e.prepend("x")
    @e[1] = @e[0]
    @e
  end
end

p Prepend.new.run

class Ints
  def initialize
    @f = []
  end

  def run
    @f.push(1)
    @f.unshift(0)
    @f.insert(1, 5)
    @f.concat([7, 8])
    @f.push(@f[0])
    @f
  end
end

p Ints.new.run

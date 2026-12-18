class ToA
  def initialize
    @a = []
  end

  def run
    @a.push(1)
    @a.to_a << "s"
    @a.push(@a[0])
    @a
  end
end

p ToA.new.run

class Tap
  def initialize
    @b = []
  end

  def run
    @b.push(1)
    @b.tap { |x| x << "s" }
    @b.push(@b[0])
    @b
  end
end

p Tap.new.run

class Itself
  def initialize
    @c = []
  end

  def run
    @c.push(1)
    @c.itself << "s"
    @c.to_ary << "t"
    @c.push(@c[0])
    @c
  end
end

p Itself.new.run

class Quiet
  def initialize
    @d = []
  end

  def run
    @d.push(1)
    @d.push(2)
    @d.each { |v| v }
    @d.reverse!
    @d.push(@d[0])
    @d.clear
    @d.push(3)
    @d.push(@d[0])
    @d
  end
end

p Quiet.new.run

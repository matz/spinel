# A lazy chain held in a local and forced in an instance_eval or
# instance_exec block reads the self of the method that built it, an
# instance method or a class method. A count argument and a chain built
# inside the block, or in a method the block calls, read the receiver.
class Box
  def initialize; @k = 10; @c = 1; end
  def kk = @k
  def n = 1
  def run
    lz = (1..2).lazy.map { |i| i * @k }
    yield lz.to_a
  end
end
class Maker
  def initialize; @k = 1; end
  def n = 2
  def go
    lz = (1..3).lazy.map { |i| i * @k }
    [Box.new.instance_eval { lz.to_a },
     Box.new.instance_eval { [kk, lz.to_a] },
     Box.new.instance_exec { lz.first(n) },
     Box.new.instance_eval { inner = (1..2).lazy.map { |i| i * @k }; inner.to_a },
     lz.first(n)]
  end
  def go2
    lz = (1..2).lazy.map { |i| i * @k }
    [Box.new.instance_eval { run { |items| items } },
     Box.new.instance_eval { run { |_| lz.to_a } }]
  end
end
p Maker.new.go
p Maker.new.go2
class CMaker
  @k = 3
  @c = 2
  def self.n = 2
  def self.go
    lz = (1..3).lazy.map { |i| i * @k }
    [Box.new.instance_eval { lz.to_a },
     Box.new.instance_exec { lz.first(n) },
     Box.new.instance_eval { @k + lz.to_a.sum },
     Box.new.instance_eval { inner = (1..2).lazy.map { |i| i * @k }; inner.to_a },
     lz.first(n)]
  end
  def self.go2
    lz2 = (1..3).lazy.map { |i| i * @k }
    lz = (1..2).lazy.map { |j| lz2.first(@c).sum + j }
    Box.new.instance_eval { lz.to_a }
  end
  def self.go3
    lz = (1..2).lazy.map { |i| i * @k }
    pr = proc { lz.to_a }
    Box.new.instance_eval(&pr)
  end
end
p CMaker.go
p CMaker.go2
p CMaker.go3

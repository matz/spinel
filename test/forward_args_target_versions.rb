# A `...` hands on what each version of its target takes: a version with keywords gets them, though the def that
# runs last takes none.
class B0
  def run(x = nil, *rest, key: "k", &b) = [x, rest, key, b && b.call(x)]
end
class K0 < B0; end
def t0(o) = p(o.run(1, 2, key: 3) { |z| z.to_s })
t0(K0.new)
class K0
  def run(...) = super
end
t0(K0.new)
class B0
  def run(*) = :base2
end
t0(K0.new)
class K0
  def run(a, b = 1) = [:kid, a, b, (super rescue :none)]
end
p K0.new.run(3)

class B1
  def run(a, b = 2) = [a, b]
end
class K1 < B1
  def run(...) = super
end
p K1.new.run(1)
class B1
  def run(a, k: 5, &b) = [a, k, b && b.call(a)]
end
p K1.new.run(1), K1.new.run(1, k: 3), K1.new.run(1) { |x| x + 1 }
class B1
  def run = :none
end
p K1.new.run
begin
  K1.new.run(1)
rescue ArgumentError => e
  puts e.message
end

class B2
  def run(x = nil, *rest, key: "k") = [x, rest, key]
end
module M2
  def run(...) = super
end
class K2 < B2
  include M2
end
p K2.new.run(1, 2, key: 3)
class B2
  def run(*) = :base2
end
p K2.new.run(1, 2, key: 3)

class B3
  def self.run(x = nil, *rest, key: "k") = [x, rest, key]
end
class K3 < B3
  def self.run(...) = super
end
p K3.run(1, 2, key: 3)
class B3
  def self.run(*) = :base2
end
p K3.run(1, 2, key: 3)

class B4
  def self.run(x = nil, *rest, key: "k") = [x, rest, key]
end
class K4 < B4
  class << self
    def run(...) = super
  end
end
p K4.run(1, 2, key: 3)
class B4
  def self.run(*) = :base2
end
p K4.run(1, 2, key: 3)

class K5
  attr_reader :r
  def initialize(x = nil, *rest, key: "k") = @r = [x, rest, key]
  def self.make(...) = new(...)
end
p K5.make(1, 2, key: 3).r
class K5
  def initialize(*a) = @r = a.size
end
p K5.make(1, 2, 3).r

class B6
  def initialize(x = nil, *rest, key: "k") = @r = [x, rest, key]
  def r = @r
end
class K6 < B6
  def initialize(...)
    super
  end
end
p K6.new(1, 2, key: 3).r
class B6
  def initialize(*a) = @r = a.size
end
p K6.new(1, 2, 3).r

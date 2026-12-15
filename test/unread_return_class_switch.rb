# A class method whose value nothing reads compiles as a void C function
# (an_unread_returns). A call through a Class value (`k.bump`) or through
# `self.class` switches on the class and puts each arm's answer in the
# switch's slot; a void arm runs for its effect and leaves the slot at its
# default, whatever the slot's type: an Integer (Acc/Bcc), an Integer that
# may be nil (Opt/Qpt), a boxed value (Arr/Brr), and the `self.class`
# switch's Integer and nilable slots (Base/Kid, Root/Leaf).
class Acc
  @n = 0
  def self.n = @n
  def self.bump
    @n += 1
  end
end

class Bcc
  @n = 0
  def self.n = @n
  def self.bump
    @n += 2
  end
end

class Opt
  @n = 0
  def self.n = @n
  def self.bump
    @n += 1 if @n < 5
  end
end

class Qpt
  @n = 0
  def self.n = @n
  def self.bump
    @n += 2 if @n < 5
  end
end

class Arr
  @hits = []
  def self.hits = @hits
  def self.bump
    @hits << 1 if @hits.size < 9
  end
end

class Brr
  @hits = []
  def self.hits = @hits
  def self.bump
    @hits << 2 if @hits.size < 3
  end
end

class Base
  @@n = 0
  def self.n = @@n
  def self.bump
    @@n += 1
  end

  def go
    self.class.bump
    self.class.bump
    nil
  end
end

class Kid < Base
  def self.bump
    @@n += 10
  end
end

class Root
  @@n = 0
  def self.n = @@n
  def self.bump
    @@n += 1 if @@n < 50
  end

  def go
    self.class.bump
    nil
  end
end

class Leaf < Root
  def self.bump
    @@n += 10 if @@n < 50
  end
end

k = ARGV.size > 5 ? Acc : Bcc
k.bump
k.bump
p [Acc.n, Bcc.n]
Opt.bump
Opt.bump
o = ARGV.size > 5 ? Opt : Qpt
o.bump
o.bump
p [Opt.n, Qpt.n]
r = ARGV.size > 5 ? Arr : Brr
r.bump
r.bump
p [Arr.hits, Brr.hits]
Base.new.go
Kid.new.go
p Base.n
Root.new.go
Leaf.new.go
p Root.n

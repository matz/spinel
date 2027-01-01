# The value of `obj.x = []` is the container the writer was handed, also where
# the run picks the writer, the writers' parameters are of different kinds or
# declared, or the writer changes what the argument reads. Each case has a
# writer name of its own, so that one does not type another's.

# a class held by an attribute of a module
module Holder
  class << self
    attr_accessor :k
  end
end
class Held
  class << self
    attr_reader :held

    def held=(v)
      @held = v
      1
    end
  end
end
Holder.k = Held
p((Holder.k.held = []) ? :t : :f)
puts 1 if (Holder.k.held = {})
x = (Holder.k.held = [])
x << 3
p x, Held.held

# parameters declared as Arrays of different kinds, and an attribute writer
class DeclInt
  attr_reader :decl

  #: (Array[Integer]) -> void
  def decl=(v)
    @decl = v
    nil
  end
end
class DeclStr
  attr_reader :decl

  #: (Array[String]) -> void
  def decl=(v)
    @decl = v
    nil
  end
end
t = DeclInt.new
u = DeclStr.new
y = (t.decl = [1])
y << 2
p y, t.decl
y = (u.decl = ["a"])
y << "s"
p y, u.decl
[t, u].each do |o|
  z = (o.decl = [])
  p z, z.equal?(o.decl)
end

class MixAttr
  attr_accessor :mix
end
class MixDecl
  attr_reader :mix

  #: (Array[Integer]) -> void
  def mix=(v)
    @mix = v
    nil
  end
end
a = MixAttr.new
a.mix = [2]
[a, MixDecl.new].each do |o|
  z = (o.mix = [])
  z << 1
  p z, o.mix
end

# hand-written writers the run picks, stored into as another kind
class RunA
  attr_reader :run

  def run=(v)
    @run = v
    0
  end
end
class RunB
  attr_reader :run

  def run=(v)
    @run = v
    nil
  end
end
[RunA.new, RunB.new].each do |o|
  o.run = [3]
  z = (o.run = [])
  z << "s"
  p z, o.run
end

class HashA
  attr_reader :tab

  def tab=(v)
    @tab = v
    0
  end
end
class HashB
  attr_reader :tab

  def tab=(v)
    @tab = v
    nil
  end
end
[HashA.new, HashB.new].each do |o|
  o.tab = { "a" => 1 }
  z = (o.tab = {})
  z[:k] = "s"
  p z, o.tab, z.equal?(o.tab)
end

# class writers the run picks
class ClsA
  class << self
    attr_reader :cls

    def cls=(v)
      @cls = v
      41
    end
  end
end
class ClsB
  class << self
    attr_reader :cls

    def cls=(v)
      @cls = v
      42
    end
  end
end
ClsA.cls = [3]
ClsB.cls = [2]
[ClsA, ClsB].each do |k|
  z = (k.cls = [])
  z << 1
  p z, k.cls, z.equal?(k.cls)
end

class CondA
  def self.cond=(v)
    41
  end
end
class CondB
  def self.cond=(v)
    42
  end
end
k = ARGV.empty? ? CondA : CondB
p(k.cond = [])

# Array.new and Hash.new
class Fresh
  attr_reader :fresh

  def fresh=(v)
    @fresh = v
    nil
  end
end
f = Fresh.new
f.fresh = [1]
z = (f.fresh = Array.new)
z << "s"
p z, f.fresh

class Table
  def table=(h)
    h
  end
end
tb = Table.new
tb.table = { 1 => 2 }
p(tb.table = (Hash.new))

# the writer changes the variable the argument read
class Changes
  def self.é=(v)
    @n = 2
    v
  end

  def self.go
    @n = 1
    self.é = @n
  end

  def num=(v)
    @n = 2
    v
  end

  def é=(v)
    @n = 2
    v
  end

  def go
    @n = 1
    self.num = @n
  end

  def accent
    @n = 1
    self.é = @n
  end
end
p Changes.go, Changes.new.go, Changes.new.accent

# An Integer or Float ivar that one class of a hierarchy leaves nil reads
# nil in the methods of the others: the slot is one, whichever class wrote it.

# The parent writes the nil, the child reads it.
class Header
  def initialize
    @mtime = nil
  end

  def mtime
    t = @mtime
    t.nil? ? -1 : t
  end
end

class Writer < Header
  def mtime=(t)
    @mtime = t.to_i
  end

  def stamp
    mt = @mtime
    if mt.nil?
      mt = 42
      @mtime = mt
    end
    mt
  end

  def raw
    @mtime
  end

  def plus_one
    @mtime + 1
  end
end

w = Writer.new
p w.raw
begin
  p w.plus_one
rescue NoMethodError => e
  puts e.message
end
p w.mtime
p w.stamp
p w.mtime
w2 = Writer.new
w2.mtime = 7
p w2.stamp
p w2.plus_one

# The child writes the nil, the parent reads it; a sibling keeps its number.
class Counter
  def initialize
    @n = 5
  end

  def get
    v = @n
    v.nil? ? 42 : v
  end
end

class Clearable < Counter
  def clear
    @n = nil
  end
end

class Plain < Counter
  def own
    v = @n
    v.nil? ? 9 : v
  end
end

c = Clearable.new
p c.get
c.clear
p c.get
p Plain.new.own
p Plain.new.get

# A class in between that never names the ivar, and a Float.
class Top
  def initialize
    @x = nil
  end
end

class Middle < Top
end

class Bottom < Middle
  def set(v)
    @x = v.to_f
  end

  def get
    v = @x
    v.nil? ? 4.5 : v
  end
end

b = Bottom.new
p b.get
b.set(7)
p b.get

# A child whose initialize does not call super leaves the ivar unset.
class Quiet < Counter
  def initialize
    @other = 1
  end
end

p Quiet.new.get

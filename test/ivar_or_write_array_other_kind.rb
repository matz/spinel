# An Array instance variable filled by `@x ||= [1]` takes an element of
# another kind through a later push, as one filled by `@x = [1]` does.
class Push
  def add(v)
    @x ||= [1]
    @x << v
  end
end

class PushCall
  def add(v)
    @x ||= [1]
    @x.push(v)
    @x
  end
end

class Front
  def add(v)
    @x ||= [1]
    @x.unshift(v)
    @x.insert(1, v)
    @x
  end
end

class Concat
  def add(v)
    @x ||= [1.5]
    @x.concat([v])
    @x
  end
end

class Filled
  def add(v)
    @x ||= Array.new(2, 0)
    @x << v
    @x
  end
end

class Guarded
  def add(v)
    @x ||= [1]
    @x << v if v
    @x.first + 1
  end
end

class Same
  def add(v)
    @x ||= [1]
    @x << v
    @x.sum
  end
end

[Push, PushCall, Front, Concat, Filled, Guarded].each do |k|
  o = k.new
  p o.add("s")
  p o.add("t")
end
s = Same.new
p s.add(2), s.add(3)

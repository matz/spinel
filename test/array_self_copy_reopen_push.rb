class Array
  def push(v)
    self << v.to_s
  end
end

class Re6
  def initialize
    @a = []
  end

  def run
    @a.push(1)
    @a.push(@a[0])
    @a
  end
end

p Re6.new.run

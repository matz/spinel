class Box
  def initialize
    @entries = []
    @count = 0
  end

  def add(a)
    @entries[@count] = a
    @count += 1
  end

  def shift_down(i)
    while i < @count - 1
      @entries[i] = @entries[i + 1]
      i += 1
    end
    @count -= 1
  end

  def dup_last
    @entries << @entries[@count - 1]
    @count += 1
  end

  def at(i)
    @entries[i]
  end
end

b = Box.new
b.add(1)
b.add(2)
b.add(3)
b.shift_down(0)
b.dup_last
puts b.at(0)
puts b.at(1)
puts b.at(2)
puts b.at(0) + b.at(1)

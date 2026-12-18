module Loud
  def [](i) = "m"
end

class Array
  prepend Loud
end

class Re3
  def initialize
    @a = []
  end

  def run
    @a.push(1)
    @a.push(@a[0])
    @a
  end
end

p Re3.new.run

# An empty container in one arm and nil in the other, in either order: the value
# is the container, and it takes elements of any kind afterwards.
def tern(k) = k > 5 ? nil : []
def ternh(k) = k > 5 ? nil : {}
def unl(k)
  unless k < 5
    nil
  else
    []
  end
end
def chain(k)
  if k > 7
    nil
  elsif k > 5
    nil
  else
    {}
  end
end
def early(k)
  return nil if k > 5
  []
end
def bare(k)
  return if k > 5
  {}
end
def by_case(k)
  case k
  when 0 then Array.new
  when 1 then ([])
  else nil
  end
end
def by_in(k)
  case k
  in 0 then Array.new
  in 1 then Hash.new
  in Integer then nil
  end
end
def mixed(k)
  case k
  in 0 then Array.new
  in 1 then "s"
  else nil
  end
end
def modifier(k) = ((raise "x" if k < 5) rescue [])

[0, 1, 9].each do |k|
  p tern(k), ternh(k), unl(k), chain(k), early(k), bare(k)
  p by_case(k), by_in(k), mixed(k), modifier(k)
end

x = nil
2.times do |i|
  p x.nil?
  x = i > 5 ? nil : []
end
x << 1
x << "a"
p x, x.size

f = ARGV.size > 5
y = f ? nil : []
y << 1
y << 2
p y, y.sum
z = f ? nil : {}
z["k"] = 1.5
p z, z["k"] + 1

class Holder
  attr_reader :list
  def initialize(k) = @list = (k > 5 ? nil : [])
end
p Holder.new(0).list, Holder.new(9).list

# a Hash returned out of a block takes any kind of key afterwards
def from_block(k)
  [k].each { |q| return(q > 5 ? nil : {}) }
end
h = from_block(0)
h[1] = 2
p h, from_block(9)

# A reopening of Kernel, Object, Integer or NilClass that holds no operator
# leaves `k * W` raising on a nil: k is not nil after it, as in a program that
# reopens none of them.
module Kernel
  private

  def twice(x) = [x, x]
end

module Kernel
end

class Object
  def label = "a #{self.class}"
end

class Integer
  def double = self + self
end

class NilClass
  def blank? = true
end

module Comparable
end

def pick(order, count, min)
  columns = []
  i = 0
  while i < count
    k = order[i]
    columns << k if k >= min
    i += 1
  end
  columns
end

def fill(counts, cells, columns, rows, width)
  rows.times do |r|
    row = r * width
    columns.each { |k| counts[k * 8 + cells[row + k]] += 1 }
  end
end

cells = Array.new(40) { |i| (i * 7) % 8 }
counts = Array.new(32, 0)
fill(counts, cells, pick([3, 0, 2, 1], 4, 1), 10, 4)
p counts

# a nil still raises where it is used
def scaled(a, i)
  k = a[i]
  r = k * 3
  [r, k.nil?]
end

p scaled([4], 0)
begin
  p scaled([4], 1)
rescue NoMethodError => e
  puts e.message
end
begin
  p pick([3, 0], 3, 1)
rescue NoMethodError => e
  puts e.message
end
p twice(1), 3.double, nil.blank?, 5.label

module ArrayHooks
  def []=(*args)
    super(*args)
  end
  def fetch(*args, &blk) = [:array, super(*args, &blk)]
  def dig(*args) = [:array, super(*args)]
  def values_at(*args) = [:array, super(*args)]
  def delete(*args, &blk) = [:array, super(*args, &blk)]
end
module HashHooks
  def []=(*args)
    super(*args)
  end
  def fetch(*args, &blk) = [:hash, super(*args, &blk)]
  def dig(*args) = [:hash, super(*args)]
  def values_at(*args) = [:hash, super(*args)]
  def delete(*args, &blk) = [:hash, super(*args, &blk)]
end
class Array; prepend ArrayHooks; end
class Hash; prepend HashHooks; end

a = [10, 20, 30]
a[1] = 99
a[0, 1] = [7, 8]
p a
p a.fetch(1), a.fetch(-1), a.fetch(9, :d)
p a.fetch(9) { |i| i * 2 }
p a.fetch(9, :d) { |i| i * 3 }
p a.fetch(1) { |i| i * 2 }
begin
  a.fetch(9)
rescue IndexError => e
  puts e.message
end
p a.dig(0), a.values_at(0, 2, 9), a.values_at
p a.delete(7), a.delete(55), a.delete(55) { |x| x + 1 }
p a

h = {1 => 2, 3 => 4}
h[5] = 6
h[1] = 0
p h
p h.fetch(1), h.fetch(9, :d)
p h.fetch(9) { |k| k * 2 }
p h.fetch(9, :d) { |k| k * 3 }
begin
  h.fetch(9)
rescue KeyError => e
  puts e.message
end
p h.dig(3), h.dig(8), h.values_at(1, 3, 8), h.values_at
p h.delete(1), h.delete(55), h.delete(55) { |k| k + 1 }
p h

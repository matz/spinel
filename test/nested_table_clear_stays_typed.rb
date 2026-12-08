# `clear` on a table of Float or Integer rows answers the table and hands
# out no row, so the table keeps its typed rows: it no longer turns into a
# general Array, nor the methods it reaches.

class Columns                     # an ivar Float table, filled, then released
  attr_reader :columns
  def initialize(nfeat) = (@columns = Array.new(nfeat) { [] })
  def add(k, v) = (@columns[k] << v; nil)
  def release! = (@columns.clear; 0)
  def total
    s = 0.0
    @columns.each { |col| col.each { |v| s += v } }
    s
  end
end

class Bins                        # an Integer table cleared and refilled
  def initialize(n) = (@n = n; @rows = Array.new(n) { [] })
  def refill(k)
    @rows.clear
    @n.times { |i| row = []; k.times { |j| row << i + j }; @rows << row }
    nil
  end
  def total
    s = 0
    i = 0
    while i < @rows.length
      r = @rows[i]
      j = 0
      while j < r.length
        s += r[j]
        j += 1
      end
      i += 1
    end
    s
  end
end

def local_clear(n)                # a local table; clear's value is the table
  t = Array.new(n) { [] }
  n.times { |i| t[i] << i * 1.5 }
  s = t[n - 1][0]
  u = t.clear
  u << [0.25]
  s + t.length + t[0][0]
end

c = Columns.new(ARGV.length + 2)
c.add(0, 0.5)
c.add(1, 1.5)
c.add(1, 2.0)
p c.total, c.columns.length
c.release!
p c.total, c.columns.length, c.columns.empty?
c.columns << [4.5]
p c.total

b = Bins.new(ARGV.length + 3)
3.times { |k| b.refill(k + 1); p b.total }

p local_clear(ARGV.length + 3)

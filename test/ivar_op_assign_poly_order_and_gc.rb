# frozen_string_literal: true
# Regression test for emit_ivar_cvar_write_stmt refactoring:
# poly ivar op-assign with user operator evaluation order (LHS read before RHS
# mutates @ivar), GC rooting of non-poly RHS temps, and bigint/cvar/array ivar writes.

class Box
  attr_reader :v
  def initialize(v)
    @v = v
  end
  def +(other)
    Box.new(@v + other)
  end
end

class Tag
  attr_reader :s
  def initialize(s)
    @s = s
  end
  def +(other)
    GC.start
    junk = Array.new(200) { |i| "junk_#{i}" }
    GC.start
    Tag.new("#{@s}:#{other}:#{junk.length}")
  end
end

class Holder
  attr_reader :x, :t, :big, :arr
  def initialize
    @x = Box.new(10)
    @t = Tag.new("init")
    @big = 10**25
    @arr = [1, 2]
  end

  def swap_and_return(n)
    @x = Box.new(999)
    n
  end

  def add_with_mutation
    # @x must be read BEFORE swap_and_return mutates @x (10 + 5 == 15, not 1004)
    @x += swap_and_return(5)
  end

  def add_int_mode
    @x = 100
    @x += 7
  end

  def add_tag_gc(prefix)
    @t += "#{prefix}_tail"
  end

  def add_tag_str_mode
    @t = "plain"
    @t += "_str"
  end

  def add_big(n)
    @big += n
  end

  def append_arr(other)
    @arr += other
  end
end

class CvarBox
  @@c = nil
  def self.run
    r0 = @@c
    @@c = 42
    @@c += 8
    [r0, @@c]
  end
end

h = Holder.new
h.add_with_mutation
puts "poly_user=#{h.x.v}"
h.add_int_mode
puts "poly_int=#{h.x}"
h.add_tag_gc("live")
puts "poly_tag=#{h.t.s}"
h.add_tag_str_mode
puts "poly_str=#{h.t}"
h.add_big(5)
puts "big=#{h.big}"
h.append_arr([3, 4])
p h.arr
p CvarBox.run

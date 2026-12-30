# a local that holds an Enumerator is read by what its own method writes to it,
# not by what a local of the same name holds in another
def collected
  cyc = [1].collect
  cyc.size
end
p collected
cyc = [1, 2].cycle
p(cyc.with_index { |x, i| break x * 10 + i if i > 2 })

def walked
  h = [4, 5].cycle
  h.with_index(1) { |x, i| break [x, i] if i == 3 }
end
h = %w[a b].collect
p(h.with_index(1) { |x, i| break "s" if ARGV.size > 99; "#{x}#{i}" })
p walked

class Holder
  g = [7].select
  p g.size
  def first_past(n)
    g = Enumerator.new { |y| k = 0; loop { y << k; k += 1 } }
    g.with_index { |x, i| break x + i if i > n }
  end
  define_method(:kept) do
    g = [1, 2, 3].select
    g.with_index { |x, i| break :none if x > 5; i.even? }
  end
end
p Holder.new.first_past(3), Holder.new.kept

# (a block's write is its method's: this one is the local with_index reads)
def in_block
  e = nil
  1.times { e = [1, 2].map }
  e.with_index { |x, i| break :big if x > 9; x + i }
end
p in_block

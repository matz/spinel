# spinel: int64
# A program's Range#sum that calls super: the builtin's sum runs, for a
# Range of Integers and of Strings, with and without a block,
# and from a method that only a send runs.
class Range
  def sum(initial_value = 0)
    if block_given? || !(first.is_a?(Integer) && last.is_a?(Integer))
      super
    else
      actual_last = exclude_end? ? (last - 1) : last
      if actual_last >= first
        initial_value + (actual_last - first + 1) * (actual_last + first) / 2
      else
        initial_value
      end
    end
  end

  def ends(x = 0) = [first, x]
end

p (1..4).sum { |i| i * 2 }
p (1..4).sum
p (1...4).sum
p (10..5).sum, (1..3).sum(10), (1...1).sum
p (0..10_000_000).sum
p ("a".."c").sum("")
p ("a".."b").sum("") { |s| s * 2 }
begin
  ("a".."c").sum
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

[(1..3), ("a".."b")].each { |r| p r.sum(r.first.is_a?(String) ? "" : 0) }

class Span < Range
end
p Span.new(1, 3).sum, Span.new("a", "c").sum("")

class Checks
  def sums = p((1..4).sum { |i| i * 2 }, ("a".."c").sum(""))
  def pairs = p(("a".."c").ends(1), (1..2).ends)
end
Checks.new.public_send(:sums)
Checks.new.public_send(:pairs)

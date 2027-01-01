# A nil among the elements of an Array is a key among Strings.
Emp = Struct.new(:name, :boss)
staff = [Emp.new("ann", nil), Emp.new("bob", "ann"), Emp.new("cat", "ann")]
bosses = staff.map(&:boss)
p bosses.tally, bosses.group_by { |b| b }.transform_values(&:size)

seen = {}
bosses.each { |b| seen[b] = true }
p seen

count = Hash.new(0)
bosses.reverse.each { |b| count[b] += 1 }
p count, count[nil]

def label(n) = n > 1 ? n.to_s : nil
p [1, 2, 2].map { |n| label(n) }.tally

words = %w[a b c].map { |w| w == "b" ? nil : w }
p words.each_with_index.to_h, words.select { |w| w != "a" }.tally

class Log
  def initialize = @codes = ["x", nil, "x"]
  def summary
    out = {}
    @codes.each { |c| out[c] = (out[c] || 0) + 1 }
    out
  end
end
p Log.new.summary

# none is nil here
p %w[a b a].tally.keys.map(&:upcase), staff.map(&:name).tally.sum { |k, v| k.size * v }

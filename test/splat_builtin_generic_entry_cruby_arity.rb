# A lone splat into a builtin beside a program class's method of the name,
# on a value whose class is decided at run time, answers every count CRuby
# takes: round/floor/ceil/truncate with digits (and round's half:),
# concat and encode with several arguments, the strip family with
# character selectors, and read with a length and a buffer
class U
  def round(*a) = [:u, a]
  def floor(*a) = [:u, a]
  def ceil(*a) = [:u, a]
  def truncate(*a) = [:u, a]
  def concat(*a) = [:u, a]
  def encode(*a) = [:u, a]
  def strip!(*a) = [:u, a]
  def lstrip!(*a) = [:u, a]
  def rstrip!(*a) = [:u, a]
  def read(*a) = [:u, a]
  def inspect = "U"
end
def t
  yield
rescue => e
  [e.class, e.message]
end
nums = [1234, 2**70, -12.345, 2.5, 3r/7, U.new, nil]
[[], [1], [-1], [2], [1.5], ["x"], [nil], [{half: :even}], [1, 2]].each do |a|
  nums.each do |v|
    p [:round, a, v.class, t { v.round(*a) }]
    p [:floor, a, v.class, t { v.floor(*a) }]
    p [:ceil, a, v.class, t { v.ceil(*a) }]
    p [:truncate, a, v.class, t { v.truncate(*a) }]
  end
end
strs = -> { ["ab  c ", +"ab  c ", "AbC".b.dup, [3, 1], U.new, 7] }
[[], [1], ["a-c"], ["x", "y"], ["UTF-8", "ASCII"], [1, 2, 3], ["z-a"], [nil]].each do |a|
  strs.call.each do |v|
    p [:concat, a, v.class, t { v.concat(*a) }, v]
    p [:encode, a, v.class, t { v.encode(*a) }]
    p [:strip!, a, v.class, t { v.strip!(*a) }, v]
    p [:lstrip!, a, v.class, t { v.lstrip!(*a) }]
    p [:rstrip!, a, v.class, t { v.rstrip!(*a) }]
  end
end
[[], [3], [nil], [3, +"buf"], [nil, +"b2"], [3, "frozen"], [3, 4], ["x"], [-1], [1, 2, 3]].each do |a|
  r, w = IO.pipe
  w.write("hello world\n")
  w.close
  [r, U.new, "str"].each do |v|
    p [:read, a, v.class, t { v.read(*a) }, t { v.read(*a) }]
  end
  r.close
end

# spinel: gc-stress
# A lambda's parameter the body reassigns holds the object it is given:
# the caller keeps alive only what it passed. A parameter the body never
# reassigns needs no root of its own.

class Box
  def initialize(w) = @w = w

  def area(x)
    junk = (1..20).map { |i| "c#{i}" * 2 }
    x * @w + junk.size
  end
end

def fill(i) = $boxes = [Box.new(i)]
def churn(n)
  rows = []
  n.times { |i| rows << [i, "s#{i}", i.to_s * 3] }
  rows.map { |row| row.map(&:to_s).join("-") }.size
end

# reassigned in the body
swap = ->(box, i) do
  fill(i)
  box = $boxes.pop
  box.area(i)
end
total = 0
6.times { |i| total += swap.call(Box.new(1), i) }
p total

# reassigned inside begin/rescue
guarded = ->(box, i) do
  begin
    fill(i)
    box = $boxes.pop
    raise "odd" if i.odd?
    box.area(i)
  rescue => e
    box.area(i) + e.message.size
  end
end
total = 0
6.times { |i| total += guarded.call(Box.new(1), i) }
p total

# a block parameter reassigned
rebind = ->(n, &blk) do
  blk = proc { |x| x + n }
  junk = (1..20).map { |i| "b#{i}" * 2 }
  blk.call(junk.size)
end
total = 0
6.times { |i| total += rebind.call(i) }
p total

# a String Range parameter reassigned: its two ends
span = ->(range, i) do
  range = ("a" * (i + 1))..("b" * (i + 1))
  other = ("x" * (i + 3))..("y" * (i + 3))
  count = churn(30)
  range.first.size + range.last.size + count + other.first.size
end
total = 0
6.times { |i| total += span.call("a".."b", i) }
p total

# a Data object parameter reassigned
Tag = Data.define(:name, :rank)
retag = ->(tag, i) do
  tag = Tag.new(name: "n" * (i + 2), rank: i)
  churn(20) + tag.name.size
end
total = 0
6.times { |i| total += retag.call(Tag.new(name: "m", rank: 0), i) }
p total

# a block's typed post parameter reassigned
def pass_down(range, n, &blk)
  return yield(n, range) if n == 0
  pass_down(range, n - 1, &blk)
end
total = 0
5.times do |i|
  total += pass_down("a".."b", 2) do |k = 0, last|
    last = ("a" * (i + 1))..("c" * (i + 2))
    other = ("x" * (i + 3))..("y" * (i + 4))
    churn(10)
    last.first + last.last + other.first.size.to_s
  end.size
end
p total

# a reassigned parameter with a long name keeps its whole name in the root
stretch = ->(a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long, i) do
  fill(i)
  a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long = $boxes.pop
  a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long_a_parameter_whose_name_runs_long.area(i)
end
total = 0
6.times { |i| total += stretch.call(Box.new(1), i) }
p total

# never reassigned
plain = ->(kept, i) { kept.area(i) }
total = 0
6.times { |i| total += plain.call(Box.new(i), i) }
p total

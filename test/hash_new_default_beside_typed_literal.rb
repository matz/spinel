# A local given `Hash.new(default)` on one path and a typed Hash literal
# on another: the default is a value the hash answers.
e = Hash.new("d")
e = { "k" => 1 } if ARGV.size > 99
p e[:x]
p e["k"]
e["n"] = 5
p e["n"]

class HndCell
  def to_s = "cell"
end
f = Hash.new(HndCell.new)
f = { "k" => 2 } if ARGV.size > 99
puts f["z"]
p f.size

g = { :a => 1.5 } if ARGV.size > 99
g = Hash.new(:none)
p g[:a]
p g.default

# A seeded inject / reduce answers whatever its block answered last, even
# when the block may answer a value of another kind than the seed.

p [1, 2].inject("a") { |s, x| x > 1 ? 5 : s }
p [1, 2].inject(:a) { |s, x| x > 1 ? 5 : s }
p [1, 2].inject("a") { |s, x| x > 1 ? :q : s }
p [1, 2].reduce(true) { |s, x| x > 1 ? "t" : s }
p [1].inject("a") { |s, x| x > 1 ? 5 : s }

class Folder
  def step(x) = x > 2 ? "s" : self
  def keep(x) = x > 99 ? [nil] : self
  def other(x) = ARGV.size > 99 ? 5 : self
  def to_s = "Folder"
  def inspect = "#<Folder>"
end

p [1, 2, 3].inject(Folder.new) { |s, x| s.step(x) }
p [1, 2].inject(Folder.new) { |s, x| s.step(x) }
p [1, 2, 3].inject(Folder.new, :step)
p [1, 2, 3].reduce(Folder.new, :step)
p [1, 2, 3].inject(Folder.new) { |s, x| s.keep(x) }
p [1, 2, 3].reduce(Folder.new, :other)

# the cases that already answered right
p [1, 2].inject("a") { 5 }
p [1, 2].inject(1.5) { |s, x| x > 1 ? 5 : s }
p [1, 2].inject(0) { |s, x| x > 1 ? "s" : s + x }
p [1, 2].inject([0]) { |s, x| x > 1 ? "s" : s }
p [1, 2].inject(Folder.new) { |s, x| x > 1 ? "s" : s }
p [1, 2].inject("a") { |s, x| s + x.to_s }
p [1, 2].inject({}) { |h, x| h.merge(x => x) }

# A class held in a variable answers `size` and `length` by its own class
# method when the call has a block, which the builtins of the name ignore.
class C0
  def self.size(*a) = "C0#{a}" + (block_given? ? yield.to_s : "-")
  def self.length = yield + 1
end
class C2 < C0
  def self.size(*a) = "C2#{a}" + (block_given? ? yield.to_s : "-")
end
class D
  def size = 9
  def self.length = yield ? nil : [yield]
end
class E
  def self.size = yield == 3
  def self.length = 1.5 * yield
end
[C0, C2, [1, 2, 3], "ab", { a: 1 }, D.new, E].each { |o| p((o.size { 3 } rescue $!.class)) }
[C0, D, E, [1, 2], "abc"].each { |o| p((o.length { 3 } rescue $!.class)) }
[D, E].each { |o| p((o.length { nil } rescue $!.class)) }
n = 0
[C0, [1]].each { |o| o.size { n += 1 } }
p n
[C0, C2].each { |o| p o.size(1, 2) { :x } }
blk = proc { 7 }
[C0, C2, [1]].each { |o| p o.length(&blk) }

# Hash.new { } is not affected by a proc method of the program's
def proc = :mine
class Maker
  def self.proc = :class_level
  def self.make = Hash.new { |x, k| [x.size, k] }
end
h = Hash.new { |x, k| [x.size, k] }
p h[1], h.default_proc.class, h.default_proc.call({a: 1}, 5)
m = Maker.make
p m[1], m.default_proc.call({a: 1}, 5)
p proc, Maker.proc

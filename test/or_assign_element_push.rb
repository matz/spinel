# `(h[k] ||= a) << v` puts an element of another kind in the Array the Hash or
# Array holds, or in the one it is given.
a = [1]
h = {}
(h[:x] ||= a) << "s"
(h[:x] ||= a).push(nil, :t)
(h[:x] ||= []).concat([2.5])
p a, h

b = [1]
h = { x: [0] }
(h[:x] &&= b) << "s"
p b, h

c = [1]
rows = []
(rows[1] ||= c) << "s"
p c, rows

class Groups
  attr_reader :all
  def initialize = @all = {}
  def seed(key, list) = @all[key] = list
  def add(key, value) = (@all[key] ||= []) << value
end
g = Groups.new
d = [1]
g.seed(:x, d)
g.add(:x, "s")
g.add(:y, 2)
g.add(:y, :z)
p d, g.all

class Base
  def put(tbl) = tbl[:rows].last[:arr][0] = :sym
end

class Sub < Base
  def put(tbl) = super
end

class Explicit < Base
  def put(tbl) = super(tbl)
end

class Floats
  def put(tbl) = tbl[:rows].first[:arr][0] = 1.5
end

class Strs
  def put(tbl) = tbl[:rows][1][:arr][0] = "s"
end

class Pushes
  def put(tbl) = tbl[:rows].last[:arr] << :sym
end

class Each
  def put(tbl) = tbl.each { |r| r[:arr][0] = "s" }
end

class Held
  def initialize(tbl)
    @tbl = tbl
  end

  def put
    @tbl[:arr][0] = :sym
  end
end

def rows = { rows: [{ n: 1, arr: [10] }, { n: 2, arr: [20] }] }

[Base, Sub, Explicit, Floats, Strs, Pushes].each do |k|
  t = rows
  k.new.put(t)
  p t
end

ta = [{ arr: [10] }, { arr: [20] }]
Each.new.put(ta)
p ta

th = { arr: [10] }
Held.new(th).put
p th

tb = [{ arr: [10] }, { arr: [20] }]
tb.each { |r| r[:arr][0] = "s" }
p tb

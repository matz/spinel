# two setters that relay to each other: a local walked in the setter and
# in a caller keeps no shared verdict, so @b's String row reads as a String
class CrossRows
  def initialize
    @a = [nil] * 8
    @b = [nil] * 8
  end
  def a_put(i, row)
    lv = row
    [["s", "q"], [7, 8]].each { |z| lv = z if i == 3 && z[0] == "s" }
    @a[i] = lv
    b_put(i + 1, lv) if i < 4
  end
  def b_put(i, r2)
    y = r2
    @b[i] = y
    a_put(i + 1, y) if i < 2
  end
  def ga(i, j) = @a[i][j]
  def gb(i, j) = @b[i][j]
end
cr = CrossRows.new
cr.a_put(0, [1, 2])
cr.a_put(3, [5, 6])
p cr.ga(0, 0), cr.gb(1, 1), cr.gb(4, 0)

class Coll
  def initialize; @log = []; end
  def each
    @log << yield(1)
    @log << yield(2)
  end
  attr_reader :log
end
class T
  def initialize; @rows = []; end
  def fill(c)
    c.each { |i| @rows << [i, i * 10] if i > 0 }
    nil
  end
  def total = @rows.size
  attr_reader :rows
end
c = Coll.new
t = T.new
t.fill(c)
c.log[0] << "str"
p t.total, c.log[0].size, c.log[0].last

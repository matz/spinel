# An Array reopened with a yielding each: the call answers the block's value.
class Array
  def each = yield([first, 0.5])
end

class Filler
  def initialize
    @list = [7]
    @rows = []
  end

  def take
    fill
  rescue IOError
    fill
  end

  def fill
    @list.each { |row| @rows << row }
  end

  def rows = @rows
end

filler = Filler.new
filler.take
p filler.rows

# A list of one class keeps its element type where a method ends in the list's
# own each, also when another class of the program yields from an each.
Entry = Struct.new(:name)

class Child
  attr_reader :pid

  def initialize(pid)
    @pid = pid
  end
end

class Supervisor
  def initialize
    @children = []
  end

  def add(pid) = @children << Child.new(pid)

  def reap
    show
  rescue IOError
    show
  end

  def show
    @children.each { |child| puts child.pid + 1 }
  end
end

supervisor = Supervisor.new
supervisor.add(1)
supervisor.add(2)
supervisor.reap
Entry.new("web").each { |value| puts value }

# An each that is the program's still answers its block's value.
class Rows
  def each = yield([2.5])
end

class Taker
  def initialize
    @rows = []
  end

  def take
    fill
  rescue IOError
    fill
  end

  def fill
    Rows.new.each { |row| @rows << row }
  end

  def rows = @rows
end

taker = Taker.new
taker.take
taker.take
p taker.rows

# So does one on a subclass of Array.
class Bag < Array
  def each = yield([size + 0.5])
end

class Filler
  def initialize
    @bag = Bag.new
    @rows = []
  end

  def take
    fill
  rescue IOError
    fill
  end

  def fill
    @bag.each { |row| @rows << row }
  end

  def rows = @rows
end

filler = Filler.new
filler.take
p filler.rows

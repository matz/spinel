# An instance variable that initialize sets on one path holds nil on the
# other. A call on it runs the method the program defines in NilClass, as
# CRuby does, where the class's method ran with no receiver.
class Writer
  def initialize = @n = 5
  def write_piece = @n
  def add(a, b) = @n + a + b
  def each_piece
    yield @n
    :done
  end
  def title = "w"
end

class NilClass
  def write_piece = nil
  def add(a, b) = "none#{a}#{b}"
  def each_piece = :skipped
  def title = "nil-title"
end

def say(x)
  puts "arg #{x}"
  x
end

class Hold
  attr_reader :wr
  attr_accessor :late

  def initialize(set)
    @wr = Writer.new if set
    @always = Writer.new
  end

  def go = @wr.write_piece
  def add = @wr.add(say(1), say(2))
  def blk = @wr.each_piece { |v| puts "piece #{v}" }
  def always = @always.write_piece
  def late_go = @late.write_piece

  def stmt
    @wr.write_piece
    :after
  end

  def chain = @wr.title.upcase
  def cond = @wr.write_piece ? "yes" : "no"
  def safe = @wr&.write_piece

  def local
    w = @wr
    w.write_piece
  end
end

def run(wr)
  r = wr.write_piece
  r == :wait_writable ? "wait" : show(r)
end

def show(r) = r.inspect

[true, false].each do |s|
  h = Hold.new(s)
  p h.go, h.add, h.blk, h.always, h.late_go, h.stmt, h.chain, h.cond, h.safe, h.local
  p run(h.wr), h.wr.write_piece, h.wr.title
  h.late = Writer.new
  p h.late_go
  w = h.wr
  p w.add(1, 2)
end

class Quiet
  def initialize(set) = (@wr = Writer.new if set)
  def go = @wr.write_piece
end

p Quiet.new(true).go
p Quiet.new(false).go

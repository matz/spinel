# An instance variable that initialize sets on one path holds nil on the
# other. A call on it runs the method_missing the program defines in
# NilClass, for a private NilClass method too.
class Writer
  def write_piece = 1
  def twice(k) = k * 2
  def hidden = "shown"
end

class NilClass
  def method_missing(n, *a) = "mm:#{n}:#{a.inspect}"
  def respond_to_missing?(n, p = false) = true

  private

  def hidden = "nil-hidden"
end

class Hold
  attr_reader :wr

  def initialize(set) = (@wr = Writer.new if set)
  def go = @wr.write_piece
  def tw = @wr.twice(4)
  def hid = @wr.hidden

  def local
    w = @wr
    w.twice(5)
  end
end

def run(wr) = wr.write_piece

[true, false].each do |s|
  h = Hold.new(s)
  p h.go, h.tw, h.local, run(h.wr), h.wr.twice(6)
  p h.hid
end

# A call that hands an Array on to a method answering it holds no copy where its value is dropped, though the call ends
# a branch: a call on a receiver that may be nil is put in one.
class Board
  attr_reader :marks
  def initialize = @marks = []
  #: (Array[Integer], Symbol) -> void
  def fill(points, mark)
    points.each { |point| @marks << "#{mark}#{point}" }
  end
end
def points(size) = [size, size / 2].map { |row| row * 2 }.first(2) + (size > 9 ? [nil].compact : [])
class Position
  attr_reader :board
  def initialize(size, board, big)
    stones = points(size)
    @board = board
    if big
      @board.fill(stones, :black)
    end
    @size = size
  end
end
p Position.new(9, Board.new, true).board.marks
p Position.new(19, Board.new, false).board.marks

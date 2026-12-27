# A call on a receiver that may be nil, where the program gives Object a method of the name: nil runs Object's, whose
# answer may be of another class than the receiver's own method gives, and whose ArgumentError is nil's alone.
class Clock
  attr_reader :at
  def initialize(at) = @at = at
end
class Position
  attr_reader :text
  def initialize(text) = @text = text
end
module Helpers
  def start = Position.new(self.class.name)
  def stop(now = 0) = Position.new("#{self.class.name} #{now}")
end
include Helpers
class Room
  attr_reader :clock
  def start(now) = @clock = Clock.new(now)
  def stop(now) = @clock = Clock.new(-now)
end
class Referee
  attr_reader :last
  def seat(room, starts)
    room.start(7) if starts
    room ? room.clock&.at : 0
  end
  def leave(room, stops)
    if stops
      room.stop(8)
    end
    room ? room.clock&.at : 0
  end
  def keep(room)
    @last = room.start(9)
    @last.at
  end
end
def find(n) = n == 1 ? Room.new : nil
def failure
  yield
rescue ArgumentError => e
  e.message
end
referee = Referee.new
p referee.seat(find(1), true), referee.seat(find(1), false), referee.seat(find(2), false)
p referee.leave(find(1), true), referee.leave(find(2), true)
p referee.keep(find(1))
p failure { referee.seat(find(2), true) }
p failure { referee.keep(find(2)) }
p start.text, stop.text

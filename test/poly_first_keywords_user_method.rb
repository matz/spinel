# `first(id: 1)` and `last(id: 1)` on a boxed receiver, where a user class
# takes the keywords as its one positional Hash. The dispatch's builtin arm
# counted from an argument temp that a keyword call does not have, and the
# generated C did not compile.
class Rows
  def initialize(ids) = @ids = ids
  def first(conditions = nil) = conditions ? @ids.find { |id| id == conditions[:id] } : @ids[0]
  def last(conditions = nil) = conditions ? @ids.rindex(conditions[:id]) : @ids[-1]
end

class Event
  def rows = Rows.new([4, 5, 5])
end

class Bare
  def rows = [7, 8]
end

class Word
  def rows = "word"
end

def attempt
  p yield
rescue TypeError, NoMethodError => e
  puts e.class
end

viewer = 5
[Event.new, Bare.new, Word.new].each do |owner|
  attempt { owner.rows.first(id: viewer) }
  attempt { owner.rows.last(id: viewer) }
  attempt { owner.rows.first(1) } unless owner.is_a?(Event)
  attempt { owner.rows.first }
end

# The value is evaluated once, and only a kept result is assigned.
calls = 0
event = [Event.new, Bare.new][calls]
own = event.rows.first(id: (calls += 1; 4)) if event
p own, calls

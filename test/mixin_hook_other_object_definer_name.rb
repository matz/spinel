# A hook that calls another object's method named like a definer
# (`alias_method`) defines nothing in its base. An include in a block that
# may not run it still compiles. That holds for a local that gets its value
# only from a `new` call too.
class Recorder
  def self.log = (@log ||= [])
  def alias_method(name) = Recorder.log << name
end

module Tracked
  def self.included(base)
    Recorder.new.alias_method(:event)
  end
end

module Logged
  def self.included(base)
    r = Recorder.new
    r.alias_method(:logged)
  end
end

class Box
  [1, 2].each { |i| include Tracked if i == 2 }
  [1, 2].each { |i| include Logged if i == 2 }
end
p Recorder.log
p Box.include?(Tracked)
p Box.include?(Logged)

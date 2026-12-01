# A local that holds a top-level class (`time = ::Time`) inside a module
# of the same name still holds the top-level class. A call on the local
# reaches that class, not the shadowing module's own method of the name
# (which recursed until the stack overflowed).
require "date"

module Shadows
  module Time
    def self.now = ::Time.now
    def self.label = "shadow"

    def self.new(*args)
      time = ::Time
      args.empty? ? now : time.public_send(:new, *args)
    end

    def self.direct(*args)
      time = ::Time
      time.new(*args)
    end

    def self.copied(*args)
      time = ::Time
      held = time
      held.new(*args)
    end

    def self.object_path(n)
      time = Object::Time
      time.at(n).year
    end

    # a bare Time here is the module itself
    def self.own_label
      own = Time
      own.label
    end
  end

  module Date
    def self.new(*args)
      date = ::Date
      date.public_send(:new, *args)
    end
  end
end

class Point
  def initialize(x) = @x = x
  def to_s = "Point(#{@x})"
end

module Geo
  module Point
    def self.new(*args)
      k = ::Point
      k.new(*args)
    end

    def self.via_object(x)
      k = Object::Point
      k.new(x)
    end
  end
end

# a top-level class nothing shadows reads the same either way
def filled(n, v)
  k = ::Array
  k.new(n, v)
end

def root(flag)
  k = ::Integer
  k = Integer if flag
  k.sqrt(17)
end

def span(flag)
  k = ::Range
  k = Range if flag
  k.new(1, 4).to_a
end

module Compact; end
class Compact::Time
  def self.build(*args)
    time = ::Time
    time.public_send(:new, *args)
  end
end

epoch = Shadows::Time.new(2024, 1, 1)
p epoch.class
puts epoch.year
p Shadows::Time.new.class
t = Shadows::Time.direct(2024, 2, 29, 13, 45, 7)
puts "#{t.year}-#{t.month}-#{t.day} #{t.hour}:#{t.min}:#{t.sec}"
puts Shadows::Time.copied(1999, 12, 31).yday
puts Shadows::Time.own_label
puts Shadows::Time.object_path(1_000_000_000)

d = Shadows::Date.new(2024, 3, 1)
p d.class
puts d.prev_day.day

puts Geo::Point.new(3)
puts Geo::Point.via_object(4)
p filled(2, 0)
p root(true), root(false)
p span(true), span(false)
puts Compact::Time.build(2030, 6, 1).year

begin
  Shadows::Time.direct(2024, 13, 1)
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

begin
  Shadows::Time.direct(1, 2, 3, 4, 5, 6, 7, 8)
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

begin
  Shadows::Date.new(2024, 2, 30)
rescue Date::Error => e
  puts "#{e.class}: #{e.message}"
end

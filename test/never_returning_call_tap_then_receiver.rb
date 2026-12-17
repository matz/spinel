# A call of a method that never returns (a throw or an exit at its end), as
# the receiver of tap or then, runs as a statement

def stop = throw(:done)

catch(:done) { stop.tap { } }
catch(:done) { stop.tap { |x| p x } }
catch(:done) { stop.then { |x| x } }
puts "plain"

# the method only subclasses define, every one ending in a throw
class Shape
  def run = area.tap { }
end

class Circle < Shape
  def area
    puts "circle"
    throw :done
  end
end

catch(:done) { Circle.new.run }
puts "dispatched"

def finish = exit(0)
finish.then { |x| x }
puts "not reached"

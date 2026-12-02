# A class value reached through a parenthesized sequence `(a; klass)`
# answers respond_to? and takes its class methods like the bare value does.
class Vehicle
  def self.build = new
  def kind = :vehicle
end

class Boat
  def self.build = :boat
end

def check(klass) = (Object.new; klass).respond_to?(:build)
def check_missing(klass) = (Object.new; klass).respond_to?(:nope)
def check_literal(klass) = (1; klass).respond_to?(:build)
def check_nested(klass) = ((Object.new; klass)).respond_to?(:build)
def build_via(klass) = (Object.new; klass).build

p check(Vehicle)
p check(Boat)
p check(String)
p check_missing(Vehicle)
p check_literal(Vehicle)
p check_nested(Boat)
p build_via(Vehicle).kind
p build_via(Boat)
p (Object.new; Vehicle).respond_to?(:build)
k = Boat
p (Object.new; k).respond_to?(:build)
p (Object.new; k).build

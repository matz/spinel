# A top-level def that calls a name nothing at the top level answers, called from a class's method: its self is that
# object, so the name reaches the object's method_missing, its attr_reader or a method define_method made.
class Example
  attr_reader :read
  define_method(:made) { 30 }

  def initialize
    @read = 20
    @lets = {notice: 10}
  end

  def method_missing(name, *args) = @lets.key?(name) ? @lets[name] : super
  def respond_to_missing?(name, all = false) = @lets.key?(name) || super
  def go = [with_missing(1), with_reader(2), with_made(3), through(4)]
end

def with_missing(n) = notice + n
def with_reader(n) = read + n
def with_made(n) = made + n
def through(n) = with_missing(n)

p Example.new.go
begin
  with_missing(1)
rescue NameError => e
  puts e.class, e.message
end

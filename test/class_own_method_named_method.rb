# A class method named `method`, as a routing DSL has, runs on a constant, on self and bare in a class body
class Route
  def self.list = @list ||= []
  def self.method(verb, path = "/", &b)
    list << [verb, path, b ? b.call : nil]
    self
  end
  def self.via = method(:head)
  def self.vias = self.method(:options, "/o")
  def go(x) = x + 1
  method :get, "/a"
  method(:post) { 3 }
  self.method(:patch, "/p") { 4 }
end
Route.method(:put, "/c")
Route.via
Route.vias
p Route.list
p Route.new.method(:go).call(1)

class Sub < Route
  method :trace, "/s"
end
p Sub.list

# another class's method is still the builtin
class Plain
  def self.hey(x) = x * 2
  M = method(:hey)
  def self.get = method(:hey)
end
p Plain.method(:hey).call(4), Plain::M.call(5), Plain.get.call(6)

# the class body's self, with a block, for the other names every class answers
class Own
  def self.tap(*a)
    yield 1 if block_given?
    p [:tap, a]
    7
  end
  def self.then(*a)
    yield 2 if block_given?
    p [:then, a]
    8
  end
  self.tap(:a) { |x| p x }
  p(self.tap(:b))
  self.then(:c) { |x| p x }
  tap(:d) { |x| p x }
end

# A Symbol of the program, a keyword's label among them, is a name a send on
# self by a run-time name may take, `binding:` too. Kernel's binding has no
# compiled form: the program is not refused for the label, and the send
# raises where the run picks it. With an argument that is CRuby's
# ArgumentError, whose argument has run first.

class Query
  def initialize(binding: "DB") = @on = binding
  def on = @on
end

class Handler
  def run(name) = send(name)
  def run_self(name) = self.__send__(name)
  def run_all(name, *args, **opts, &blk) = send(name, *args, **opts, &blk)
  def run_block(name) = send(name) { 4 }
  def run_locals(name)
    sum = 0
    [1, 2].each { |x| sum += x }
    [sum, binding.local_variable_get(:sum), send(name)]
  end
  def self.run(name) = send(name)
  def self.index = "class index"
  def index = "index"
  def add(a, b: 1) = a + b
  def twice = yield * 2
  def run_one(name) = send(name, (puts "arg"; 1))
  def run_key(name) = send(name, b: 1)
end

def top(name) = send(name)
def shown = "shown"

class Base
  def run(name) = send(name)
  def run_with(name, v) = send(name, v)
  def title = "base"
end
class Bound < Base
  def binding = "bound"
end
class Unbound < Base; end

names = { index: 0, add: 1, twice: 2, shown: 3, binding: 4, title: 5 }.keys
p Query.new(binding: "X").on
h = Handler.new
p h.run(names[0]), h.run_self(names[0]), Handler.run(names[0])
p h.run_all(names[1], 2, b: 3), h.run_block(names[2]), h.run_locals(names[0])
p top(names[3])
p Bound.new.run(names[4]), Unbound.new.run(names[5])
begin
  h.run_one(names[4])
rescue ArgumentError => e
  puts e.class
end
begin
  h.run_key(names[4])
rescue ArgumentError => e
  puts e.class
end
begin
  Unbound.new.run_with(names[4], 1)
rescue ArgumentError => e
  puts e.class
end

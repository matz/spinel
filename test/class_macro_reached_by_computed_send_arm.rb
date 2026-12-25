# A class macro whose calls are all expanded was refused for its own body's
# define_method once the program spelled :method and sent a computed name:
# the send's `method` arm captures every method name, the macro's among them,
# and that guess counted as a call of it.
class Model
  def self.column(name, type)
    define_method(name) { @v }
    @types = type
  end
  def initialize(v) = @v = v
end
class Item < Model
  column :id, :integer
end
class Table
  def column(name) = [name]
end
class Req
  attr_reader :method
  def initialize(m) = @method = m
end
def conv(f) = f ? f.to_proc : nil
OPTS = { up: :upcase, n: nil }
pr = conv(OPTS[:up])
p pr.call("ab")
p conv(OPTS[:n])
p Item.new(3).id
p Table.new.column(:x)
p Req.new("GET").method
p :method
def run(name, recv, *args) = recv.send(name, *args)
NAMES = { a: :upcase, b: :method }
p run(NAMES[:a], "ab")
p run(NAMES[:b], "ab", :size).call

# `f.to_proc` of a boxed value that may be a Symbol sends by the Symbol's name: of the names the program spells, those
# of its Symbols. One a String alone spells is none of them, and no method of that name takes its arguments from there.
class Box
  attr_accessor :v
  def initialize(v) = @v = v
  def twice = @v * 2
  def scale(k) = @v * k
  def add(a, b = 1) = @v + a + b
  def hidden = "hidden #{@v}"
  def other = "other #{@v}"
  def load(x) = "load #{x}"
  alias parse load
  def file(x) = self.load(x)
  private def priv = 1
end

def conv(opts)
  f = opts[:f]
  f ? f.to_proc : nil
end

def try(pr, *a)
  p pr.call(*a)
rescue NoMethodError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

# a store under a key the run gives: any Symbol of the program may be there
opts = { g: 1 }
%w[a b].each { |k| opts[k.to_sym] = k }

box = Box.new(4)
try conv({ f: :twice }), box
try conv({ f: :add }), box, 3
try conv({ f: :add }), box, 3, 4
try conv({ f: :parse }), box, 5
try conv({ f: :upcase }), "abc"
try conv({ f: :priv }), box
try conv({ f: :nope }), box
try conv({ f: proc { |x| x } }), 9
try conv({ f: box.method(:add) }), 1
p conv({ g: 2 })

# a String spells these
puts "scale", "hidden", "other"
p box.scale(3), box.file(6)

# and a Symbol made of one is one all the same
try conv({ f: "hidden".to_sym }), box
try conv({ f: "oth".+("er").to_sym }), box
try conv({ f: %w[hidden].map(&:to_sym).first }), box
try conv({ f: Box.instance_methods(false).sort.find { |m| m.to_s.start_with?("oth") } }), box
made = {}
made[["f"].first.to_sym] = "hidden".to_sym
try conv(made), box
try conv({ "f" => "hidden" }.to_h { |a, b| [a.to_sym, b.intern] }), box

# `new` by such a name, and the classes only a table holds
class Single
  def initialize(n = 5) = @n = n
  def run = @n + 1
end
p [Single, 1][0].new.run
class Other
  def initialize(n = 5) = @n = n
  def run = @n
end
p conv({ f: :new }).call(Other, "s").run
p [Other, 1][0].new.run

# A builtin's method a class made private, or undefined, by a word of its body
# is refused on a receiver known only at run time too.
class Text < String
  private :upcase
  undef_method :downcase
end
class List < Array
  private :size, :first, :map
end
class Table < Hash
  private :key?
end
class Plain
  private :to_s, :then
  undef_method :hash
  def go(o) = o.to_s
  def own = to_s.class
end
class Below < Plain
end
class Opened < Plain
  public :to_s
end
class Defines < Plain
  def to_s = "defined"
end
class Failure < StandardError
  private :message
end

def report
  p yield
rescue NoMethodError => e
  puts e.message
  p e.name, e.args
end

def up(x) = x.upcase
def down(x) = x.downcase
def size_of(x) = x.size
def first_of(x, n) = x.first(n)
def map_of(x) = x.map { |v| v }
def key(x, k) = x.key?(k)
def str(x) = x.to_s.class
def nav(x) = x&.to_s.class
def hash_of(x) = x.hash.class
def then_of(x) = x.then { |v| v.class }
def text(x) = x.message

report { up(Text.new("a")) }
report { up("b") }
report { up(:c) }
report { down(Text.new("A")) }
report { down("B") }
report { size_of(List.new([1])) }
report { size_of([1, 2]) }
report { size_of("abc") }
report { first_of(List.new([1]), 1) }
report { first_of([3, 4], 1) }
report { map_of(List.new([1])) }
report { map_of([5]) }
report { key(Table.new, :a) }
report { key({ a: 1 }, :a) }
[Plain.new, Below.new, Opened.new, Defines.new, 1, nil].each do |x|
  report { str(x) }
  report { nav(x) }
end
report { Plain.new.go(Below.new) }
report { Plain.new.own }
report { hash_of(Plain.new) }
report { hash_of(3) }
report { then_of(Below.new) }
report { then_of(3) }
report { text(Failure.new("x")) }
report { text(RuntimeError.new("y")) }
report { [Text.new("a"), 1].first.upcase }
report { [Plain.new, 1].map { |v| v.to_s } }
report { [Below.new, 1].first.public_send(:then) { 1 } }
report { [Below.new, 1].first.send(:then) { 1 } }

# a call that runs before the word too
class Later; end
report { str(Later.new) }
class Later
  private :to_s
end
report { str(4) }

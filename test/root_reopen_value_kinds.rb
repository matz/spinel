# spinel: int64
# A boxed call without arguments of a name that Object or Rational is given: each kind of value keeps the builtin's
# method where its class has one, and runs the program's where it has none.
class Object
  def to_i = "own"
  def size = "own"
  def message = "own"
end
class Rational
  def real = "rational"
end
class Plain; end
class Failure < StandardError; end
class Items < Array; end
Pair = Struct.new(:left, :size)
def label
  e = yield
  e == "own" || e == "rational" ? e : "builtin"
rescue => z
  z.class.name
end
def ask(x)
  r = [label { x.to_i }, label { x.size }, label { x.message }, label { x.real }]
  puts r.join(" ")
end
File.open(__FILE__) do |file|
  values = [1, 2**70, 1.5, true, false, nil, :a, "12", [1], ["a"], [1.5], [:a], [1, nil], { a: 1 }, { "a" => 1 },
            { 1 => 2 }, (1..2), (1.0..2.0), ("a".."c"), Time.at(0), 1r, Complex(1, 0), /a/, proc { 1 },
            1.method(:+), Object.new, file, File.stat(__FILE__), StandardError.new("m"), KeyError.new("k"),
            Queue.new, Mutex.new, "ab".match(/a/), [1].each, Random.new(1), String, Kernel, Encoding::UTF_8, Plain.new,
            Failure.new("f"), Items.new, Pair.new(1, 2)]
  values.each_with_index { |v, i| print i, " "; ask(v) }
end

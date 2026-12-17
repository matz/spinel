# A pattern on a value that may be of more than one class calls the program's deconstruct_keys(*) and
# deconstruct(*), and hands deconstruct_keys the pattern's keys (nil for **rest).
class Foo
  def deconstruct_keys(*) = {a: 1}
end
x = Foo.new
x = 1 if ARGV.size > 99
p((x in {a: 1}))
y = Foo.new
y = "s" if ARGV.size > 99
p((y in {a: 1}))
case y
in {a: Integer => v} then p v
end
class Bar
  def deconstruct(*) = [1]
end
z = Bar.new
z = 1 if ARGV.size > 99
p((z in [1]))
class Baz
  def deconstruct_keys(*ks) = {k: ks}
end
w = Baz.new
w = nil if ARGV.size > 99
w = 2 if ARGV.size > 98
case w
in {k: [[:k]]} then p :keys
in {k: [nil]} then p :nil
in {k: x} then p x
end
case w
in {k: [nil]} then p :nil
in {**r} then p r
end
class Qux
  def deconstruct_keys(ks) = {k: ks}
end
q = Qux.new
q = nil if ARGV.size > 99
q = 2 if ARGV.size > 98
case q
in {k: [:k]} then p :keys
in {k: nil} then p :nil
end
p((q in {k: [:k]}))

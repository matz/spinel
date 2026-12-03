# A frozen typed Array read from an attribute that may hold another kind of
# value raises FrozenError for a push or an unshift of a value of another
# element kind, as CRuby checks the frozen state first.
class Box
  attr_reader :v
  def initialize(v) = @v = v
end
Box.new("x") if ARGV.size > 99
b = [1, 2].freeze
p((Box.new(b).v.unshift("a") rescue $!.class))
p((Box.new(b).v.push("a") rescue $!.class))
p((Box.new(b).v.unshift(3) rescue $!.class))
p((Box.new(b).v << "a" rescue $!.class))
p((Box.new(b).v.insert(1, "a") rescue $!.class))
p((Box.new(b).v.append(:s) rescue $!.class))
p((Box.new(b).v.prepend(1.5) rescue $!.class))
p((Box.new(b).v.push("a", "b") rescue $!.message))

f = [1.5].freeze
p((Box.new(f).v.push("a") rescue $!.class))
p((Box.new(f).v.unshift(nil) rescue $!.class))
s = ["s"].freeze
p((Box.new(s).v.push(1) rescue $!.class))
p((Box.new(s).v.unshift(2) rescue $!.class))

# a frozen Array's FrozenError names it
p((Box.new(b).v.push("a") rescue $!.message))
p((Box.new(b).v.push("a") rescue $!.receiver.equal?(b)))

# not frozen: the value goes in
c = [1, 2]
Box.new(c).v.push(3)
Box.new(c).v.unshift(0)
Box.new(c).v.insert(1, 9)
p c
p b

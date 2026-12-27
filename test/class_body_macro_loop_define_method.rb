# A class method a class body calls that defines a method for each name it
# is given, by define_method in a loop's block: each method's block reads
# the loop's parameter as it was in its own round.
module Flags
  def flags(*names)
    names.each do |name|
      define_method("#{name}?") { !!@flags[name] }
      define_method("#{name}!") { |v = true| @flags[name] = v; self }
    end
  end
end
class Opt
  extend Flags
  flags :verbose, :dry_run
  def initialize = @flags = {}
end
o = Opt.new
p o.verbose?, o.verbose!.verbose?, o.dry_run?, o.dry_run!(nil).dry_run?
p Opt.instance_methods(false).sort

# a send of the name, and the arguments handed on
module Loud
  def shout(*names) = names.each { |n| define_method(:"#{n}!") { |*a, **k| send(n, *a, **k).to_s.upcase + "!" } }
end
class Greeter
  extend Loud
  def hi(n = "x", greet: "hi") = "#{greet} #{n}"
  def num = 3
  shout :hi, :num
end
g = Greeter.new
p g.hi!, g.hi!("bob", greet: "yo"), g.num!

# an index, the method's own parameters, a block in the block, an Array argument
class Indexed
  def self.make(pre, *names)
    names.each_with_index { |n, i| define_method("#{pre}_#{n}") { |x = i| [pre, n, i, x, [1].map { |z| [z, i, pre] }] } }
  end
  def self.list(names) = names.each { |n| define_method(n) { n.to_s } }
  make :go, :a, :b
  list [:c, :d]
end
p Indexed.new.go_a, Indexed.new.go_b(9), Indexed.new.c, Indexed.new.d

# a loop in a loop, a method that defines one for each, the class's own methods
class Nested
  def self.pairs(*names) = names.each { |n| [:x, :y].each { |m| define_method("#{n}_#{m}") { [n, m] } } }
  def self.one(n) = define_method("#{n}1") { n }
  def self.each_one(*names) = names.each { |n| one(n) }
  def self.own(*names)
    names.each { |n| define_singleton_method("#{n}s") { n }; attr_accessor n }
  end
  pairs :a, :b
  each_one :c, :d
  own :e, :f
end
n = Nested.new
n.e = 5
p n.a_x, n.a_y, n.b_x, n.b_y, n.c1, n.d1, Nested.es, Nested.fs, n.e, n.f

# a parameter of the name a local outside has
class Shadow
  def self.make(*names)
    n = :outer
    names.each { |n| define_method("#{n}!") { n } }
    define_method(:o) { n }
  end
  make :a, :b
end
p Shadow.new.a!, Shadow.new.b!, Shadow.new.o

# locals of the loop's block, and a round that defines nothing
class Locals
  def self.make(*names, on: true)
    names.each do |n|
      key = "k_#{n}"
      twin = n
      define_method("#{n}!") { "<#{key}>" if on }
      define_method("#{n}?") { twin } unless n == :c
    end
  end
  make :a, :b
  make :c, on: false
end
l = Locals.new
p l.a!, l.b!, l.c!, l.a?, l.b?, l.respond_to?(:c?)

# a macro call ahead of the class method whose loop computes the name
class Later
  def self.show(*names) = names.each { |n| puts n }
  show :early
  def self.checks(*names)
    names.each do |n|
      key = "#{n}_ok?"
      define_method(key) { n }
    end
  end
  checks :disk, :net
end
p Later.new.disk_ok?, Later.new.net_ok?

# a loop that makes singleton methods alone
class Single
  def self.singles(*names)
    names.each { |n| define_singleton_method("#{n}?") { n } }
  end
  singles :one, :two
end
p Single.one?, Single.two?

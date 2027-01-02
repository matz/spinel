# What runs at the root of a constant path (`pick` of `pick::Inner`) runs once
# ahead of a call that names the class without reading the path.
class Outer
  class Inner
    class << self
      attr_accessor :acc
    end
    attr_reader :v
    Pair = Struct.new(:a, :b)
    def self.go(n) = n + 1

    class Deep
      def self.go(n) = n * 10
    end
  end
end

class Left
  class Part
    class << self
      attr_accessor :acc
    end
  end
end

class Right
  class Part
    class << self
      attr_accessor :acc
    end
  end
end

def pick
  puts "pick"
  Outer
end

def arg(v)
  puts "arg #{v}"
  v
end

# accessors and operator writes
p pick::Inner.acc
p(pick::Inner.acc = arg(1))
p pick::Inner.acc += arg(2)
p pick::Inner.acc &&= arg(3)
pick::Inner.acc = nil
p pick::Inner.acc ||= arg(4)
p pick::Inner.acc ||= arg(5)
pick::Inner.acc -= 1
p Outer::Inner.acc

def twice = pick::Inner.acc += 1
p [twice, twice]

# ... on a class the run picks, and through a value that is no class
def choose(i)
  puts "choose #{i}"
  [Left, Right, nil][i]
end

p choose(1)::Part.acc ||= 6
p choose(1)::Part.acc += 1
p [Left::Part.acc, Right::Part.acc]
begin
  choose(2)::Part.acc ||= 1
rescue TypeError => e
  puts e.message
end

# a root in parentheses
p((pick)::Inner::Deep.go(1))
p((pick::Inner)::Deep.go(2))
p((puts("first"); pick)::Inner.go(arg(3)))
p((pick)::Inner.acc ||= 1)

# a block run on the class
p(pick::Inner::Deep.class_eval { go(4) })
p(pick::Inner.class_exec(arg(2)) { |x| go(x) })
p(pick::Inner.instance_eval { go(4) })
p(pick::Inner.class_eval { |k| k.go(5) })
pick::Inner.class_eval { p self }

# reflection
p pick::Inner::Pair.members
p pick::Inner.instance_methods(false)
p pick::Inner.method_defined?(:v)
p pick::Inner.method(:go).call(1)
p pick::Inner.instance_method(:v).name

# a constant set under a condition
class Outer
  Maybe = Inner if ARGV.empty?
  Never = Inner unless ARGV.empty?
end
p pick::Maybe.go(1)
begin
  pick::Never.go(1)
rescue NameError => e
  puts e.message
end

# an alias of the class is read once, for a call that reads it and one that does not
class Outer
  Same = Inner
end
p pick::Same.name
p pick::Same.go(1)
p pick::Same&.superclass
pick::Same.name
p(pick::Same == Outer::Inner)
p pick::Same.allocate.class
roots = [Outer]
p roots.shift::Same.to_s

# the receiver of a Method, a block's last call, a block's parameter
p pick::Inner.method(:go).receiver
p [1, 2].map { |x| pick::Inner.go(x) }
def each_once = yield(3)
p(each_once { |x| pick::Inner.go(x) })
p(pick::Same.instance_eval { |k| k.go(5) })

# a root that is no class under a constant set under a condition
begin
  p choose(2)::Part.name
rescue TypeError => e
  puts e.message
end
def none(i) = [Outer, nil][i]
begin
  p none(1)::Maybe::Deep.name
rescue TypeError => e
  puts e.message
end

# ... and where the value picks another class
class Empty; end
p defined?((ARGV.empty? ? Empty : Outer)::Inner::Deep)

# the root runs on the self around the call, not on the class the block runs on
class Outer
  class Named
    def self.pick = puts("not this one")
    def self.go(n) = n + 2
  end
end
p(pick::Named.class_eval { go(1) })
p(pick::Named.class_exec(arg(1)) { |x| go(x) })

# an operator write through a root that is no class
def boxed(i) = [Outer, nil, 3][i]
p boxed(0)::Inner.acc ||= 9
[1, 2].each do |i|
  p boxed(i)::Inner.acc ||= 9
rescue TypeError => e
  puts e.message
end
begin
  p pick::Never.acc += 1
rescue NameError => e
  puts e.message
end

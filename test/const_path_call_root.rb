# A call at the root of a constant path runs once for a read, a write and a
# class-method call, and twice for defined? when the path above it names a
# class (the check and the read), as CRuby does; a path that names a class is
# a static value in Spinel, which dropped the call under it.
module Outer
  VALUE = 1
  module Inner
    DEEP = 2
    OTHER = [1]
    def self.hi = "hi"
  end
end

def own(tag)
  puts "called #{tag}"
  Outer
end

p own(1)::VALUE
p own(2)::Inner
p own(3)::Inner::DEEP
p own(4)::Inner::OTHER
p own(5)::Inner::DEEP.succ
p own(6)::Inner.hi
x = own(7)::Inner
p x

own(8)::A = 5
own(9)::Inner::B = 6
own(10)::Inner::C ||= 7
p [Outer::A, Outer::Inner::B, Outer::Inner::C]

p defined?(own(11)::VALUE)
p defined?(own(12)::NOPE)
p defined?(own(13)::Inner)
p defined?(own(14)::Inner::DEEP)
p defined?(own(15)::Inner::NOPE)
p defined?(own(16)::NOPE::X)

$n = 0
def ret(v)
  $n += 1
  v
end

p defined?(ret(5)::Inner::VALUE), $n
p defined?(ret(nil)::Inner::VALUE), $n
p defined?(ret(Outer)::Inner::VALUE), $n

module Outer
  module Inner
    ABSENT = 1 if ARGV.length > 0
  end
end

def boom(v)
  $n += 1
  raise "boom" if v
  Outer
end

$n = 0
p defined?(ret(Outer)::Inner::ABSENT), $n
p defined?(boom(true)::Inner::DEEP), $n
p defined?(boom(false)::Inner::DEEP), $n

# ... and under a path of two classes or more, for a call, a writer and `new`
class Tree
  class Branch
    class Leaf
      attr_reader :v

      def initialize(v)
        @v = v
      end

      def self.x=(v)
        p [:x, v]
      end

      def self.go(*v) = v

      def self.twice
        yield 1
        yield 2
      end

      class Vein
        def self.go(v) = v
      end
    end
  end
end

def tree
  puts "tree"
  $n += 1
  Tree
end

$n = 0
tree::Branch::Leaf.x = 1
p(tree::Branch::Leaf.x = $n)
p(tree::Branch::Leaf.x = [])
tree::Branch::Leaf.go(1)
p tree::Branch::Leaf.go($n, 2)
p tree::Branch::Leaf::Vein.go($n)
tree::Branch::Leaf.twice { |v| p v }
p tree::Branch::Leaf.new($n).v
p [tree::Branch::Leaf.go(1), tree::Branch::Leaf.go(2)]
p tree::Branch::Leaf.go(tree::Branch::Leaf.go($n))
p(tree::Branch::Leaf&.x = 3)
p $n

# arguments with an effect, through one class, an alias and a Struct
class Root
  class One
    class Two
      def self.go(v) = v
      def self.x=(v)
        p [:x, v]
      end
    end
    Same = Two
    Pair = Struct.new(:a, :b)
    def self.go(v) = v
    def self.kw(a:, b: 1) = [a, b]
  end
end

def root
  puts "root"
  Root
end

def arg(v)
  puts "arg #{v}"
  v
end

p root::One.go(arg(1))
root::One.go(arg(2))
p root::One.kw(b: arg(3), a: arg(4))
p root::One::Same.go(arg(5))
p(root::One::Same.x = arg(6))
p root::One::Pair.new(arg(7), arg(8)).to_a
p [arg(9), root::One.go(arg(10)), arg(11)]

# a method spliced into its own block runs the root for each call
def nested(x) = root::One::Two.go(yield(x))
p nested(1) { |a| nested(a) { |b| a + b } }

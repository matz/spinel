# The value of `obj.x = v` is v as it was when the writer was called, and for
# an empty literal the object the writer was handed, on every way a call takes:
# a class the run picks, `obj.class`, a value that is a class or an object, a
# writer that takes a block, and one that changes the variable v was read from.

# declared writers of a class the run picks
module Kind
  class One
    class << self
      attr_reader :value_kind
      #: (Array[Integer]) -> void
      def value_kind=(v)
        @value_kind = v
        nil
      end
    end
  end
  class Two
    class << self
      attr_reader :value_kind
      #: (Array[String]) -> void
      def value_kind=(v)
        @value_kind = v
        nil
      end
    end
  end
  k = ARGV.empty? ? One : Two
  z = (k.value_kind = [])
  p z.equal?(k.value_kind)
  z << 1
  p z, k.value_kind
end

# an attribute of one class, a method of another
module Mix
  class Attr; class << self; attr_accessor :value_mix; end; end
  class One; def self.value_mix=(v); 0; end; end
  class Two; def self.value_mix=(v); nil; end; end
  Attr.value_mix = [1]
  k = ARGV.empty? ? Attr : One
  z = (k.value_mix = [])
  z << 1
  p z, Attr.value_mix, z.equal?(Attr.value_mix)
end

# a writer that takes a block
module Blk
  class One; def self.value_blk=(v, &b); @v = v; 1; end; end
  class Two; def self.value_blk=(v, &b); @v = v; 2; end; end
  k = ARGV.empty? ? One : Two
  p(k.value_blk = [])
end

# the class of an object
module Obj
  class A
    #: (Array[Integer]) -> Array[Integer]
    def self.w_obj=(v)
      v << 1
      v
    end
  end
  a = A.new
  z = (a.class.w_obj = [])
  p z
end

# a class or an object
module Either
  class A
    #: (Array[Integer]) -> void
    def self.w_either=(v)
      v << 1
    end
  end
  class B
    def w_either=(v)
      v << 2
    end
  end
  o = ARGV.empty? ? A : B.new
  z = (o.w_either = [])
  p z
end

# a store the declared Arrays cannot hold
module Push
  class A
    #: (Array[Integer]) -> void
    def self.w_push=(v)
      @w = v
    end
  end
  class B
    #: (Array[Integer]) -> void
    def self.w_push=(v)
      @w = v
    end
  end
  k = ARGV.empty? ? A : B
  z = (k.w_push = [])
  z << "s"
  p z
end

# an assignment in the receiver of another
module Nest
  class A
    def self.w_nest=(v)
      nil
    end
    def self.x_nest=(v)
      v
    end
  end
  class B < A
  end
  k = ARGV.empty? ? A : B
  z = ((p(k.w_nest = []); k).x_nest = 1)
  p z
end

# a writer that runs a block changing the captured local
module Cap
  class C
    def initialize(&b) = @b = b
    def é_cap=(v)
      @b.call
      v
    end
    def num_cap=(v)
      @b.call
      v
    end
  end
  n = 1
  c = C.new { n = 2 }
  x = (c.é_cap = n)
  p x, n
end

module Glob
  def self.run
    n = 1
    o = Object.new
    k = Class.new
    pr = proc { n = 2 }
    $pr_glob = pr
    x = (W.v_glob = n)
    p x, n
  end
  class W
    def self.v_glob=(v)
      $pr_glob.call
      v
    end
  end
  run
end

module Boxed
  class A
    def self.w_boxed=(v)
      $change_boxed.call
      v
    end
  end
  n = 1
  $change_boxed = -> { n = 2 }
  k = ARGV.empty? ? A : 0
  z = (k.w_boxed = n)
  p z, n
end

# a receiver that changes it is evaluated first
module Ord
  class A
    def self.w_ord=(v)
      v
    end
  end
  class B < A
  end
  n = 1
  change = -> { n = 2 }
  k = ARGV.empty? ? A : B
  z = ((change.call; k).w_ord = n)
  p z, n
end

module Self
  class A
    def self.w_self=(v); v; end
    def self.go
      @n = 1
      z = (pick.w_self = @n)
      p z, @n
      @n = 5
      z = (self.w_self = @n)
      p z, @n
    end
    def self.pick; @n = 2; ARGV.empty? ? self : B; end
  end
  class B < A; end
  A.go
  class Q
    def nx_self=(v); @a = v + 1; v; end
    def go; @a = 1; x = (self.nx_self = @a); p x, @a; end
  end
  Q.new.go
end

# classes held by an attribute of a module
module Held
  class << self
    attr_accessor :k
  end
  class A
    class << self
      attr_reader :v_held

      def v_held=(x)
        @v_held = x
        nil
      end
    end
  end
  class B
    class << self
      attr_reader :v_held

      def v_held=(x)
        @v_held = x
        nil
      end
    end
  end
  Held.k = B
  Held.k = A
  z = (Held.k.v_held = [])
  z << 1
  p z, Held.k.v_held, z.equal?(Held.k.v_held)
  z = (Held.k.v_held = [2])
  p z, Held.k.v_held
end

# the receiver and the writer both change the variable
module Both
  class A
    def self.w_both=(v)
      @n = [99]
      GC.start
      v
    end

    def self.pick
      puts "pick"
      @n = [5, "x"]
      ARGV.empty? ? self : B
    end

    def self.go
      @n = [1]
      z = (pick.w_both = @n)
      p z, @n
      puts "read" if (pick.w_both = @n)
      [0, 1].each do |i|
        q = (i > 0 ? (pick.w_both = @n) : 3)
        p q
      end
    end
  end
  class B < A
  end
  A.go

  class Item
    def set(x) = @n = x

    def me
      @n = 6
      self
    end

    def go
      @n = 7
      z = (me.class.w_item = @n)
      p z, @n
    end

    def self.w_item=(v)
      $item_both.set(98)
      v
    end
  end
  $item_both = Item.new
  $item_both.go
end

# an assignment in the receiver of another one has a value of its own
module Nested
  class A
    def self.in_n=(v)
      99
    end

    def self.out_n=(v)
      v
    end

    def self.é_n=(v)
      nil
    end
  end

  def self.pick(n)
    p n
    A
  end

  p(pick(A.in_n = 1).out_n = 2)
  p(pick(A.in_n = 3).é_n = 4)
  (A.é_n = []).tap { |v| p v }
  (A.é_n = 5).tap { |v| p v }
end

# a receiver that is a path of constants from a call runs once
module Outer
  class Inner
    def self.w_path=(v)
      v
    end
  end

  def self.pick
    puts "pick"
    @n = 2
    Outer
  end

  def self.go
    @n = 1
    p(pick()::Inner.w_path = @n)
  end
  go
end

# what stands beside the assignment keeps its order
module Beside
  class A
    class In
      def self.w_in=(v)
        77
      end
    end

    def self.me
      puts "me"
      @n = 3
      self
    end

    def self.w_be=(v)
      $be_g = 9
      78
    end

    def self.go
      p [o(1), (me::In.w_in = 2)].max
      printf("%d %d\n", o(4), (me::In.w_in = 5))
      @n = 0
      printf("%d %d\n", o(6), (me.w_be = @n))
    end

    def self.o(n)
      puts "o#{n}"
      n
    end
  end
  A.go

  # a global the receiver sets
  def self.first
    $be_g = 2
    A
  end
  $be_g = 1
  p(first.w_be = $be_g)
  p $be_g
end

# the object of `obj.class` is made once, one held by value too
module Once
  class Vo
    attr_reader :a

    def initialize(a)
      @a = a
    end

    def self.w_vo=(v)
      3
    end
  end

  class Us
    def self.w_us=(v)
      4
    end

    def me
      puts "us"
      @n += 1
      self
    end

    def mk
      puts "mk"
      @n += 1
      Vo.new(@n)
    end

    def go
      @n = 1
      p(me.class.w_us = @n)
      p mk.a
      p(mk.class.w_vo = @n)
      p @n
    end
  end
  Us.new.go
end

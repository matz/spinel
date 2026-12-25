# `block_given?` in a `define_method` block asks of the frame the block is written in, not of the method's call
class C
  def self.mk
    define_method(:g) { block_given? }
    define_method(:h) { |x = 0| [x, block_given?] }
    define_method(:n) { [1].map { block_given? } }
  end
  mk

  define_method(:t) { block_given? }
end
p C.new.g, C.new.g { 1 }, C.new.h(2) { 3 }, C.new.n { }, C.new.t { }

define_method(:u) { block_given? ? :yes : :no }
define_singleton_method(:v) { block_given? }
p u { 1 }, v { }

def own = block_given?
p own, own { }

# a def which a call hands a block: the frame has one
class G
  def self.handed = define_method(:xx) { block_given? }
  def self.plain = define_method(:yy) { block_given? }
end
G.handed { 1 }
G.plain
p G.new.xx { 1 }, G.new.yy { 1 }

# a lambda or a proc as the body asks of the frame it is written in too
class Lambdas
  define_method(:arrow, -> { block_given? })
  define_method(:word, lambda { block_given? })
  define_method(:prc, proc { block_given? })
end
o = Lambdas.new
p o.arrow { 1 }, o.word { 1 }, o.prc { 1 }

# a parameter's default asks in the same frame, and a singleton method's lambda does
class Defaults
  define_method(:arrow, ->(x: block_given?) { [x, block_given?] })
  define_method(:blk) { |x = block_given?| [x, block_given?] }
  define_singleton_method(:sing, -> { block_given? })
end
p Defaults.new.arrow, Defaults.new.arrow { 1 }
p Defaults.new.blk, Defaults.new.blk { 1 }
p Defaults.sing { 1 }

# A program-defined to_enum or enum_for receives its original arguments
# and block when called with a block, while unrelated classes still keep
# Kernel#to_enum and Kernel#enum_for size blocks.
class Box
  def items
    return to_enum(:items) { 42 } unless block_given?
    yield 1
    yield 2
  end

  def items_ef
    return enum_for(:items_ef) { 77 } unless block_given?
    yield 10
  end
end

class CustomToEnum
  def to_enum(name)
    [:custom_te, name, block_given? ? yield : :no_block]
  end

  def run_bare(v)
    to_enum(:foo) { v + 1 }
  end

  def run_self(v)
    self.to_enum(:bar) { v + 2 }
  end

  def run_early_return
    to_enum(:early) { return :escaped }
    :not_reached
  end
end

class CustomBlk
  def to_enum(name, &blk)
    [:blk, name, blk ? blk.call : nil]
  end
end

class CustomZeroArg
  def to_enum
    [:zero, block_given? ? yield : :no_block]
  end
end

class CustomOpt
  def to_enum(name, opt = 10)
    [:opt, name, opt + 5, block_given? ? yield : nil]
  end
end

class CustomKw
  def to_enum(name, scale: 2)
    [:kw, name, scale * (block_given? ? yield : 0)]
  end
end

class CustomSplat
  def to_enum(name, *rest)
    [:splat, name, rest, block_given? ? yield : nil]
  end
end

class CustomEnumFor
  def enum_for(name)
    [:custom_ef, name, block_given? ? yield : :no_block]
  end

  def run
    enum_for(:baz) { 7 }
  end
end

module EnumMixin
  def to_enum(name)
    [:mixin, name, block_given? ? yield : :no_block]
  end
end

class MixedIn
  include EnumMixin
  def run
    to_enum(:mix) { 55 }
  end
end

class AliasedToEnum
  def my_enum(name)
    [:aliased, name, block_given? ? yield : :no_block]
  end
  alias to_enum my_enum

  def run
    to_enum(:qux) { 11 }
  end
end

class AliasMethodToEnum
  def target(name)
    [:alias_method, name, block_given? ? yield : :no_block]
  end
  alias_method :to_enum, :target
end

class DefinedToEnum
  define_method(:to_enum) do |name|
    [:defined, name]
  end
end

class ClassToEnum
  def self.to_enum(name)
    [:class_te, name, block_given? ? yield : :no_block]
  end

  def self.run
    to_enum(:cls_bare) { 88 }
  end
end

obj = Object.new
def obj.to_enum(name)
  [:singleton, name, block_given? ? yield : :no_block]
end

def call_poly(x)
  r = x.to_enum(:each) { 99 }
  r.is_a?(Enumerator) ? [:enum, r.to_a] : r
end

p Box.new.items.size
p Box.new.items.to_a
p Box.new.items_ef.size
p Box.new.items_ef.to_a

te = CustomToEnum.new
p te.run_bare(41)
p te.run_self(97)
p te.to_enum(:ext) { 123 }
p te.run_early_return

p CustomBlk.new.to_enum(:cb) { 33 }
p CustomZeroArg.new.to_enum { 44 }
p CustomOpt.new.to_enum(:co) { 55 }
p CustomKw.new.to_enum(:ck, scale: 3) { 6 }
a = [1, 2]
p CustomSplat.new.to_enum(:cs, *a) { 7 }
p CustomSplat.new.to_enum(:cs2, 3, 4) { 8 }
p CustomEnumFor.new.run
p MixedIn.new.run
p AliasedToEnum.new.run
p AliasMethodToEnum.new.to_enum(:am) { 12 }
p DefinedToEnum.new.to_enum(:dm) { 13 }
p ClassToEnum.to_enum(:cls) { 14 }
p ClassToEnum.run
k = ClassToEnum
p k.to_enum(:cls_var) { 15 }
p obj.to_enum(:sg) { 16 }
p call_poly(CustomToEnum.new)
p call_poly([1, 2, 3])

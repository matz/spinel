# Folded interpolated symbol names in undef and alias update method-name
# metadata and respect core-method redefinition checks accurately.
class BacktickTop
  def runner(cmd) = "top:#{cmd}"
  alias :"#{"`"}" :runner
  def go = `hello`
end
puts BacktickTop.new.go

class ToStrAlias
  def my_str = "converted"
  alias :"#{"to_str"}" :my_str
end
puts "val:" + ToStrAlias.new

class ArrayInterpOk
  define_method(:"[1]") { :arr }
  undef :"#{[1]}"
end
p ArrayInterpOk.new.respond_to?(:"[1]")

I = Integer
class I
  def unrelated_helper = :ok
end
class AliasNoRedef
  def m1 = :yes
  undef :"m#{1}"
end
p AliasNoRedef.new.respond_to?(:m1)

class String
  def own_tmp = :tmp
  undef :"#{"own_tmp"}"
end
p "a".respond_to?(:own_tmp)

module ShadowCore
  class Integer
    def to_s = "gone"
  end
  class Array
    def to_s = "gone"
  end
end
class ShadowCoreOk
  def gone = :yes
  define_method(:"1") { :one }
  define_method(:"[1]") { :arr }
  undef :"#{1}"
  undef :"#{[1]}"
end
p [ShadowCoreOk.new.respond_to?(:gone), ShadowCoreOk.new.respond_to?(:"1"), ShadowCoreOk.new.respond_to?(:"[1]")]

module ScopedAmbig
  Foo = 1 + 2
end
class Foo
  def to_s = "hi"
end
class ScopedAmbigOk
  def m1 = :yes
  undef :"m#{1}"
end
p ScopedAmbigOk.new.respond_to?(:m1)

# An included hook's guard `k.include Impl unless k.method_defined?(:m)`
# sees the methods the class has from its builtin superclass (Array#each,
# Hash#keys, String#upcase) and a Struct's or Data's member readers, as
# CRuby's method_defined? does. Such a guard is true: the include is skipped.
module Impl
  def each = "impl"
  def keys = "impl"
  def upcase = "impl"
  def m = "impl"
  def zork = "zimpl"
end
module Mix
  def self.included(k)
    k.include Impl unless k.method_defined?(:each)
  end
end
module MixK
  def self.included(k)
    k.include Impl unless k.method_defined?(:keys)
  end
end
module MixU
  def self.included(k)
    k.include Impl unless k.method_defined?(:upcase)
  end
end
module MixM
  def self.included(k)
    k.include Impl unless k.method_defined?(:m)
  end
end
module MixZ
  def self.included(k)
    k.include Impl unless k.method_defined?(:zork)
  end
end
module MixP
  def self.included(k)
    if k.public_method_defined?(:keys)
      k.class_eval { def tag = "had keys" }
    else
      k.class_eval { def tag = "no keys" }
    end
  end
end

class Z < Array; include Mix; end
puts Z.new.each.class
class J < Hash; include MixK; include MixP; end
p J.new.keys
puts J.new.tag
class K < String; include MixU; end
puts K.new("ab").upcase
S = Struct.new(:m) { include MixM }
puts S.new(1).m
D = Data.define(:m) { include MixM }
puts D.new(2).m
class E < Struct.new(:m, :z); include MixM; end
puts E.new(3, 4).m
class P; include Mix; include MixP; end
puts P.new.each, P.new.tag
class Z2 < Array; include Mix; include MixZ; end
puts Z2.new.each.class, Z2.new.zork
class U < String; undef_method :upcase; include MixU; end
puts((U.new("ab").upcase rescue "undefined"))
# A reopening of a core class or module above the builtin superclass
# counts too: a private word or an undef_method there takes the method away.
module GMsg; def self.included(k); if k.method_defined?(:message) then k.class_eval { def gm = "T" } else k.class_eval { def gm = "F" } end; end; end
module GFull; def self.included(k); if k.method_defined?(:full_message) then k.class_eval { def gf = "T" } else k.class_eval { def gf = "F" } end; end; end
module GMin; def self.included(k); if k.method_defined?(:min_by) then k.class_eval { def gn = "T" } else k.class_eval { def gn = "F" } end; end; end
class PlainErr < StandardError; include GMsg; end
class PlainHash < Hash; include GMin; end
puts "plain #{PlainErr.new.gm} #{PlainHash.new.gn}"
class Exception; undef_method :full_message; private :message; end
module Enumerable; private :min_by; end
class WordErr < StandardError; include GMsg; end
class UndefErr < ArgumentError; include GFull; end
class WordHash < Hash; include GMin; end
puts "worded #{WordErr.new.gm} #{UndefErr.new.gf} #{WordHash.new.gn}"
# A module prepended into a reopened builtin ancestor, with a private method
# of the guarded name: CRuby sees the private one, so the include runs.
module HideMinBy; private def min_by(*) = super; end
module Enumerable; prepend HideMinBy; end
module MinByImpl; def min_by = "impl"; end
module MinByMix
  def self.included(k)
    k.include MinByImpl unless k.method_defined?(:min_by)
  end
end
class MinByHash < Hash; include MinByMix; end
p MinByHash.ancestors.include?(MinByImpl)
# A module prepended into String stands on no Array subclass's lookup path.
module HideStrEach; private def each(*) = super; end
class String; prepend HideStrEach; end
module ArrEachImpl; def each = "impl"; end
module ArrEachMix
  def self.included(k)
    k.include ArrEachImpl unless k.method_defined?(:each)
  end
end
class ArrEach < Array; include ArrEachMix; end
p ArrEach.ancestors.include?(ArrEachImpl)

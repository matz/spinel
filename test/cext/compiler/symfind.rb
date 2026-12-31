require_relative "symfind"
p SymFind.lookup("already_here") == :already_here
["runtime", "nul\0", "é"].each do |prefix|
  name = prefix + "_from_extension_729"
  p SymFind.lookup(name)
  p SymFind.lookup(name)
  sym = name.to_sym
  p SymFind.lookup(name) == sym
end
p SymFind.lookup("é_from_extension_729".b)
p SymFind.lookup("already_here".b)
p SymFind.lookup("nul\0_from_extension_729more")

# names CRuby has as Symbols from the program's source and the builtins,
# none written as a Symbol here
module SymFindNames
  CONST_OF_729 = 1
end
class SymFindHolder
  attr_writer :written_729
  def initialize = @held_729 = 1
  def helper_729(keyed_729: 1) = keyed_729
end
p SymFindNames::CONST_OF_729 + SymFindHolder.new.helper_729
["helper_729", "keyed_729", "@held_729", "written_729=", "@written_729", "SymFindNames", "SymFindHolder", "CONST_OF_729",
 "puts", "length", "+", "[]=", "respond_to?", "each_with_object"].each { |name| p SymFind.lookup(name) }
p SymFind.lookup("unused" + "_name_729")
# a class path is no Symbol, and the names a singleton attribute, a String's
# define_method and a block's own locals have are
module SymFindOuter729; class SymFindInner729; end; end
class SymFindOne729
  class << self
    attr_accessor :single_729
  end
  define_method("stringed_729") { 1 }
end
[1].each { |block_729; shadow_729| inner_729 = block_729 }
["SymFindInner729", "SymFindOuter729::SymFindInner729", "single_729=", "@single_729", "stringed_729",
 "block_729", "shadow_729", "inner_729"].each { |name| p SymFind.lookup(name + "") }
# a "#" a String's define_method spells, an accessor a Struct's block adds,
# and a local of a block inside a method
class SymFindOne729
  define_method("hash729#marker") { 1 }
  def walk_729 = [1].each { |x| deep_729 = x }
end
SymFindPair729 = Struct.new(:left_729) { attr_accessor :extra_729 }
["hash729#marker", "hash729", "@extra_729", "extra_729=", "@left_729", "deep_729"].each { |name| p SymFind.lookup(name + "") }
# the names the compiler gives an unnamed Struct and the block a hook evals
Struct.new(:anon_729)
module SymFindHook729
  def self.included(base) = base.class_eval { def hooked_729 = 1 }
end
class SymFindHost729; include SymFindHook729; end
p SymFindHost729.new.hooked_729, (0..3000).count { SymFind.lookup("StructAnon_#{_1}") }
p SymFind.lookup("__spinel" + "_detached")
p SymFind.lookup16("puts" + "")
begin
  SymFind.lookup("a\xFF".dup.force_encoding("US-ASCII"))
rescue EncodingError => e
  p e.class
end
# a builtin's class method, and a program name the compiler's own look like
__cextlocal_729 = 1
p SymFind.lookup("sq" + "rt"), SymFind.lookup("base" + "name")
p SymFind.lookup("__cext" + "local_729")
# a binary Symbol is found by its bytes, a UTF-8 String of them raises
bytes = "\xFF_binary_729".b
p SymFind.lookup(bytes)
made = bytes.to_sym
p SymFind.lookup(bytes) == made
begin
  SymFind.lookup(bytes.dup.force_encoding("UTF-8"))
rescue EncodingError => e
  p e.class
end
# a "#__" the program writes itself is part of its name
class SymFindMarked729
  define_method("markedhash729#__marker") { 2 }
  define_method("condhash729#__condition") { 3 }
end
p SymFindMarked729.new.public_send("markedhash729#__marker")
["markedhash729", "markedhash729#__marker", "condhash729", "condhash729#__condition"].each { |name| p SymFind.lookup(name + "") }

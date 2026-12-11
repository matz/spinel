module M1
  SHARED_CONST = :m1
  def tag = :m1
  def chain = "M1->" + super
end

module M3
  def tag = :m3
  def chain = "M3->" + super
end

class K
  def chain = "K"
end

p K.new.chain
p "ab".upcase

include M1
K.include(M1)
K.prepend(M1)
p tag
p 1.tag
p K.new.chain
p SHARED_CONST

require_relative "toplevel_include_lib"
p tag
p 1.tag
p "x".lib_greet
p K.new.lib_greet
p K.new.chain
p "ab".upcase
p TOP_CONST
p SHARED_CONST
p Object.include?(LibTopMod)

include M3
K.include(M3)
K.prepend(M3)
p tag
p 1.tag
p K.new.chain
p Object.include?(M1)
p Object.include?(M3)

# Reopening Object / String after earlier foreign mixins preserves exact load order
# and keeps earlier String.prepend guarded ahead of its statement.
module M4
  def tag = :m4
end
class Object
  include M4
end
class String
  def str_helper = :ok
end
p tag
p 1.tag
p "ab".str_helper

# Conditional include of a module wrapping Kernel or an unrelated inner mixin
# must not falsely refuse unrelated bare Kernel calls.
module WrapKernel
  include Kernel
end
module InnerOther
  def other_only = 1
end
module WrapDup
  include InnerOther if ARGV.empty?
  include InnerOther
end
include WrapKernel if ARGV.empty?
include WrapDup if ARGV.empty?
puts "wrap-ok"

# Nested require_relative inside `class Object` whose file has top-level `include`
# must interleave in exact CRuby order between the surrounding `Object` includes.
module NestedA
  def nested_chain = "A"
end
module NestedB
  def nested_chain = "B" + super
end
module NestedC
  def nested_chain = "C" + super
end
class Object
  include NestedA
  require_relative "toplevel_include_nested_lib"
  include NestedC
end
puts Object.new.nested_chain

# Split outer class body around a nested require_relative whose file reopens the
# class (both with `< Object` becoming def_node and plain reopen): load order
# must stay A -> B -> D (`DBA` chain, `D` wins over `B` over `A`).
module SplitA
  def split_chain = "A"
  def split_ab = "A"
  def split_winner = "A"
end
module SplitB
  def split_chain = "B" + super
  def split_ab = "B"
  def split_winner = "B"
end
module SplitD
  def split_chain = "D" + super
  def split_winner = "D"
end
class SplitReopen
  include SplitA
  require_relative "toplevel_include_nested_reopen_lib"
  include SplitD
end
class SplitPlain
  include SplitA
  require_relative "toplevel_include_nested_reopen_plain_lib"
  include SplitD
end
puts SplitReopen.new.split_chain
puts SplitReopen.new.split_ab
puts SplitReopen.new.split_winner
puts SplitPlain.new.split_chain
puts SplitPlain.new.split_ab
puts SplitPlain.new.split_winner

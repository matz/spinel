# Builtin reopening `unless method_defined?` must follow cross-file load order:
# files required before the guard count; files required after do not.
require_relative "builtin_method_defined_cross_file_lib"

class String
  unless method_defined?(:sp_cross_md_a)
    def sp_cross_md_a
      "from_main"
    end
  end

  unless method_defined?(:sp_cross_md_b)
    def sp_cross_md_b
      "from_main_b"
    end
  end

  unless method_defined?(:sp_cross_md_chain)
    def sp_cross_md_chain
      "chain_from_main"
    end
  end

  unless method_defined?(:sp_cross_md_after)
    def sp_cross_md_before_lib2
      "ran_before_lib2"
    end
  end
end

require_relative "builtin_method_defined_cross_file_lib2"

puts "x".sp_cross_md_a
puts "x".sp_cross_md_b
puts "x".sp_cross_md_chain
puts "x".sp_cross_md_before_lib2
puts "x".sp_cross_md_after

# Mid-body require_relative: visibility replay and guard execution order,
# plus enclosing-class def after a nested class ::String guard.
class String
  def sp_cross_md_seed
    "seed"
  end

  require_relative "builtin_method_defined_cross_file_lib3"

  def sp_cross_md_vis
    "pub_from_main"
  end

  unless method_defined?(:sp_cross_md_vis)
    def sp_cross_md_vis
      "fallback_should_not_run"
    end
  end

  unless method_defined?(:sp_cross_md_choice)
    def sp_cross_md_choice
      "choice_from_main"
    end
  end

  class ::String
    unless method_defined?(:sp_cross_md_future)
      def sp_cross_md_selected
        "nested_ran"
      end
    end
  end

  def sp_cross_md_future
    "defined_later"
  end
end

puts "x".sp_cross_md_vis
puts "x".sp_cross_md_choice
puts "x".sp_cross_md_selected

# Nested class with same leaf name must not suppress top-level ::String fallback.
module OuterMd
  class String
    def sp_cross_md_outer_only
      "from_outer"
    end
  end
end

class String
  unless method_defined?(:sp_cross_md_outer_only)
    def sp_cross_md_outer_only
      "bi_not_outer"
    end
  end

  # Protected method counts for method_defined? but not for public_method_defined?.
  protected
  def sp_cross_md_prot
    "prot"
  end
  public

  unless method_defined?(:sp_cross_md_prot)
    def sp_cross_md_prot
      "wrong_md"
    end
  end

  unless public_method_defined?(:sp_cross_md_prot)
    def sp_cross_md_prot
      "pub_override"
    end
  end

  # A reopening nested inside a dropped guard arm must not suppress a later guard.
  def sp_cross_md_gate
    "gate"
  end

  unless method_defined?(:sp_cross_md_gate)
    class ::String
      public def sp_cross_md_dropped
        "wrong_dropped"
      end
    end
  end

  unless method_defined?(:sp_cross_md_dropped)
    def sp_cross_md_dropped
      "kept_after_dropped_arm"
    end
  end
end

puts "x".sp_cross_md_outer_only
puts "x".sp_cross_md_prot
puts "x".sp_cross_md_dropped

# Array-form private, undef_method, and core-table miss on Enumerable.
class String
  def sp_cross_md_arr_priv
    "before_arr_priv"
  end
  private [:sp_cross_md_arr_priv]

  unless method_defined?(:sp_cross_md_arr_priv)
    def sp_cross_md_arr_priv
      "fallback_after_arr_priv"
    end
  end

  def sp_cross_md_undef
    "before_undef"
  end
  undef_method :sp_cross_md_undef

  unless method_defined?(:sp_cross_md_undef)
    def sp_cross_md_undef
      "fallback_after_undef"
    end
  end
end

module Enumerable
  unless method_defined?(:class)
    def sp_cross_md_enum_no_class
      "enum_no_class"
    end
  end
end

puts "x".sp_cross_md_arr_priv
puts "x".sp_cross_md_undef
puts [1].sp_cross_md_enum_no_class

# Nested requires: inner defines publicly, outer then defines privately;
# statement order must be preserved at their shared region so main runs the fallback.
class String
  require_relative "builtin_method_defined_cross_file_outer"

  unless method_defined?(:sp_cross_md_nested_vis)
    def sp_cross_md_nested_vis
      "fallback_after_nested_priv"
    end
  end
end

puts "x".sp_cross_md_nested_vis

# An unordered guard in a conditionally required file must not block topological
# ordering of a proven predecessor guard required before main's guard.
if ARGV.include?("--load-cond-guard")
  require_relative "builtin_method_defined_cross_file_cond"
end

class String
  def sp_cross_md_topo_seed
    "topo_seed"
  end

  require_relative "builtin_method_defined_cross_file_topo"

  unless method_defined?(:sp_cross_md_topo_choice)
    def sp_cross_md_topo_choice
      "topo_from_main"
    end
  end
end

puts "x".sp_cross_md_topo_choice

# Ancestor source edit (`Comparable` undef_method) before trusting the core table.
require_relative "builtin_method_defined_cross_file_anc"

class String
  unless method_defined?(:between?)
    def between?(_a, _b)
      "fallback_between"
    end
  end
end

puts "b".between?("a", "c")

# Root-anchored `class ::Array` inside a module (Array is never shadowed in this
# program, so desugar_root_scoped_constants rewrites ::Array to ConstantReadNode).
module ArrayPluginMd
  class ::Array
    def sp_cross_md_arr_plugin
      "from_array_plugin"
    end
  end
end

class Array
  unless method_defined?(:sp_cross_md_arr_plugin)
    def sp_cross_md_arr_plugin
      "wrong_array_fallback"
    end
  end
end

puts [1].sp_cross_md_arr_plugin

# Deferred lambdas must not act as eager requires or mutate class visibility.
_lazy_loader = -> { require_relative "builtin_method_defined_cross_file_lazy" }

class String
  _lazy_priv = -> { private }
  def sp_cross_md_after_lambda
    "pub_after_lambda"
  end

  unless method_defined?(:sp_cross_md_after_lambda)
    def sp_cross_md_after_lambda
      "wrong_after_lambda"
    end
  end

  unless method_defined?(:sp_cross_md_lazy)
    def sp_cross_md_lazy
      "fallback_for_lazy"
    end
  end

  # BEGIN runs before body statements, so the public def below wins over BEGIN's private def.
  def sp_cross_md_begin
    "pub_after_begin"
  end

  unless method_defined?(:sp_cross_md_begin)
    def sp_cross_md_begin
      "wrong_begin_fallback"
    end
  end

  # self.private and attr_reader must be tracked.
  attr_reader :sp_cross_md_attr
  unless method_defined?(:sp_cross_md_attr)
    def sp_cross_md_attr
      "wrong_attr_fallback"
    end
  end

  def sp_cross_md_self_priv
    "before_self_priv"
  end
  self.private :sp_cross_md_self_priv

  unless method_defined?(:sp_cross_md_self_priv)
    def sp_cross_md_self_priv
      "fallback_after_self_priv"
    end
  end
end

BEGIN {
  class String
    private def sp_cross_md_begin
      "priv_from_begin"
    end
  end
}

puts "x".sp_cross_md_after_lambda
puts "x".sp_cross_md_lazy
puts "x".sp_cross_md_begin
p "x".sp_cross_md_attr
puts "x".sp_cross_md_self_priv

# Reopening nested directly inside `class Object` reopens ::String.
class Object
  class String
    def sp_cross_md_in_obj
      "from_class_object"
    end
  end
end

class String
  unless method_defined?(:sp_cross_md_in_obj)
    def sp_cross_md_in_obj
      "wrong_obj_fallback"
    end
  end
end

puts "x".sp_cross_md_in_obj

# Implicitly-private names (initialize_clone) must not count as public for method_defined?.
class Hash
  def initialize_clone(other)
    super
  end
  unless method_defined?(:initialize_clone)
    def sp_cross_md_impl_priv_ok
      "impl_priv_kept"
    end
  end
end
puts({}.sp_cross_md_impl_priv_ok)

# Top-level include into Object affects String#method_defined? at run time.
module SpCrossMdTopMod
  def sp_cross_md_top_inc
    "from_top_include"
  end
end
include SpCrossMdTopMod
class String
  unless method_defined?(:sp_cross_md_top_inc)
    def sp_cross_md_top_inc
      "wrong_top_inc_fallback"
    end
  end
end
puts "x".sp_cross_md_top_inc

# Guard inside a lambda runs when called (after a later def), not at lambda creation.
sp_cross_md_deferred = -> {
  class String
    unless method_defined?(:sp_cross_md_later_def)
      def sp_cross_md_later_def
        "wrong_lambda_guard"
      end
    end
  end
}
class String
  def sp_cross_md_later_def
    "from_later_def"
  end
end
sp_cross_md_deferred.call
puts "x".sp_cross_md_later_def

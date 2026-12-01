# A receiverless require or require_relative inside an instance_eval /
# instance_exec block resolves against the block receiver's class, not the
# lexical enclosing method's class:
# - when the receiver defines require / require_relative, call it;
# - when the enclosing class defines require but the receiver does not,
#   keep Kernel#require (LoadError for an unknown file);
# - explicit Kernel.require still calls Kernel#require.

class Inner
  def require(path) = [:inner_req, path]
  def require_relative(path) = [:inner_rel, path]
end

class SubInner < Inner
end

class PrivInner
  private
  def require(path) = [:priv_req, path]
end

class Plain
end

class Outer
  def require(path) = [:outer_req, path]

  def run_inner
    p [:in_method_computed, Inner.new.instance_eval { require(ARGV[0] || "x") }]
    p [:in_method_literal, Inner.new.instance_eval { require("lit_a") }]
    p [:in_method_exec, Inner.new.instance_exec("exec_a") { |x| require(x) }]
    p [:in_method_rel, Inner.new.instance_eval { require_relative(ARGV[0] || "rel_a") }]
    p [:in_method_sub, SubInner.new.instance_eval { require(ARGV[0] || "sub_a") }]
    p [:in_method_priv, PrivInner.new.instance_eval { require(ARGV[0] || "priv_a") }]
    p [:in_method_own, require(ARGV[0] || "own_a")]
    p [:plain_does_not_hit_outer, (begin; Plain.new.instance_eval { require(ARGV[0] || "__no_such_file_spinel_test__") }; rescue LoadError; :load_error; end)]
    p [:nil_does_not_hit_outer, (begin; nil.instance_eval { require(ARGV[0] || "__no_such_file_spinel_test__") }; rescue LoadError; :load_error; end)]
    p [:kernel_recv_still_loads, (begin; Inner.new.instance_eval { Kernel.require(ARGV[0] || "__no_such_file_spinel_test__") }; rescue LoadError; :load_error; end)]
  end
end

Outer.new.run_inner
p [:top_level_computed, Inner.new.instance_eval { require(ARGV[0] || "top_x") }]
p [:top_level_literal, Inner.new.instance_eval { require("top_lit") }]
p [:top_level_exec, Inner.new.instance_exec("top_ex") { |x| require(x) }]

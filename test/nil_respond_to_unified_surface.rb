# Unified NilClass builtin surface & table-driven respond_to? checks:
# nullable object by_cls splits, nullable exception splits, NilClass reopenings,
# defined? presence checks, and table-driven builtin types.

require "time"

class NilClass
  def nil_reopen_m
    :from_nil
  end
end

class BaseObj
  def base_only; 1; end
end

class SubObj < BaseObj
  undef_method :instance_eval
  undef_method :public_method
  undef_method :<=>
  undef_method :puts
  def pretty_print; end
  def sub_only; 2; end
  def nil_reopen_m; :from_sub; end
end

def check_obj(o)
  p [
    o.respond_to?(:instance_eval),
    o.respond_to?(:public_method),
    o.respond_to?(:<=>),
    o.respond_to?(:__id__),
    o.respond_to?(:rationalize),
    o.respond_to?(:pretty_print),
    o.respond_to?(:sub_only),
    o.respond_to?(:nil_reopen_m),
    o.respond_to?(:puts, true),
    o.respond_to?(:puts, false),
    defined?(o.instance_eval) != nil,
    defined?(o.pretty_print) != nil,
  ]
end

check_obj(BaseObj.new)
check_obj(SubObj.new)
check_obj(nil)

class CustomErr < StandardError
  def pretty_print; end
  def custom_detail; 42; end
  def nil_reopen_m; :from_err; end
end

def check_exc(flag)
  e = flag == 1 ? CustomErr.new("boom") : flag == 2 ? StandardError.new("std") : nil
  p [
    e.respond_to?(:pretty_print),
    e.respond_to?(:custom_detail),
    e.respond_to?(:nil_reopen_m),
    e.respond_to?(:instance_eval),
    e.respond_to?(:rationalize),
    e.respond_to?(:puts, true),
  ]
end

check_exc(1)
check_exc(2)
check_exc(0)

# Class-side builtin reopening visibility (rto_check_universal / rto_check_const_class)
module Math
  private_class_method :cbrt
end

# Builtin surfaces through cplan_respond_to_static table
sym = :hello
pr = ->(x) { x + 1 }
tm = Time.utc(2026, 1, 2, 3, 4, 5)
rg = (1..5)
en = [1, 2].each
big = 1 << 100

p [
  sym.respond_to?(:upcase),
  sym.respond_to?(:no_such_sym_m),
  pr.respond_to?(:call),
  pr.respond_to?(:no_such_proc_m),
  tm.respond_to?(:year),
  tm.respond_to?(:iso8601),
  tm.respond_to?(:no_such_time_m),
  rg.respond_to?(:begin),
  rg.respond_to?(:no_such_range_m),
  en.respond_to?(:next),
  en.respond_to?(:each),
  big.respond_to?(:bit_length),
  $stdout.respond_to?(:write),
  Math.respond_to?(:cbrt),
  Math.respond_to?(:cbrt, true),
]

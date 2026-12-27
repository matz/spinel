# frozen_string_literal: true
# Regression test for emit_call_exception_arms refactor:
# - Exception#equal?(non_exc) evaluates receiver and argument side effects
# - Exception#set_backtrace and subclass == GC-root freshly allocated receivers
# - Poly exception set_backtrace / exception / overridden message under GC churn

$log = []

def mk_bt(i)
  GC.start
  Array.new(50) { |k| "frame_#{i}_#{k}" }
end

class SubErr < StandardError
  attr_reader :code
  def initialize(msg, code = 0)
    super(msg)
    @code = code
  end
end

class CustomMsgErr < StandardError
  def message
    GC.start
    Array.new(40) { |k| "m#{k}" }
    "custom:#{super}"
  end
end

# 1. TY_EXCEPTION#equal?(non_exc) preserves receiver and arg side effects
e1 = begin
  raise RuntimeError, "boom"
rescue => ex
  ex
end

r = ($log << :recv; e1).equal?(($log << :arg; 42))
r_dm = ($log << :recv2; e1).equal?(($log << :arg2; e1).detailed_message(highlight: false))
eq_dm = ($log << :sub_r; SubErr.new("a")) == (($log << :sub_a; e1).detailed_message(highlight: false); SubErr.new("a"))
puts "equal_int=#{r},dm=#{r_dm},sub_dm=#{eq_dm},log=#{$log.join(',')}"
puts "equal_self=#{e1.equal?(e1)},equal_nil=#{e1.equal?(nil)}"

# 2. Freshly allocated receiver in set_backtrace + subclass ==
30.times do |i|
  bt = RuntimeError.new("tmp_#{i}").set_backtrace(mk_bt(i))
  raise "bad bt" unless bt.length == 50 && bt[0] == "frame_#{i}_0"
  raise "sub eq1" unless SubErr.new("same", i) == SubErr.new("same", i + 1)
  raise "sub eq2" if SubErr.new("a", i) == SubErr.new("b", i)
end
puts "gc_set_bt_and_eq=ok"

# 3. Poly exception set_backtrace, exception, and overridden message under GC
arr = [CustomMsgErr.new("hi"), RuntimeError.new("plain"), 123]
arr[1].set_backtrace(mk_bt(99))
puts "poly_bt=#{arr[1].backtrace[0]}"
puts "poly_msg=#{arr[0].message}"
cpy = arr[1].exception("newmsg")
puts "poly_exc=#{cpy.message}"

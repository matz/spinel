# spinel: int64
# frozen_string_literal: true
# Regression test for emit_call_module_fn_arms refactoring:
# - Marshal.dump(obj, io) evaluates obj before io (including g_pre-hoisting io) and roots both across dump/GC
# - ::Encoding.name_list, ::Encoding.aliases, and aliased E = Encoding work in both inference and codegen
# - Process.daemon evaluates and roots arguments before arity check
# - Integer.sqrt, Math.log(x, base), Warning[]=, GC.start(full_mark:)

$log = []

class DumpObj
  def initialize(v)
    @v = v
  end
  def marshal_dump
    GC.start
    Array.new(100) { |i| "pad_#{i}" }
    GC.start
    [@v]
  end
  def marshal_load(arr)
    @v = arr[0]
  end
  attr_reader :v
end

def make_obj
  $log << "obj"
  DumpObj.new(42)
end

r, w = IO.pipe
ret = Marshal.dump(make_obj, begin
  $log << "io"
  w
rescue
  w
end)
w.close
loaded = Marshal.load(r)
r.close
puts "marshal=#{ret.equal?(w)},#{loaded.v},#{$log.join(',')}"

E = Encoding
nl = ::Encoding.name_list
al = ::Encoding.aliases
puts "enc=#{nl.include?('UTF-8')},#{al.is_a?(Hash)},#{E.name_list.include?('UTF-8')}"

dlog = []
def darg(log, tag)
  log << tag
  GC.start
  "arg_#{tag}"
end
err = begin
  Process.daemon(darg(dlog, "a"), darg(dlog, "b"), darg(dlog, "c"))
rescue ArgumentError
  "argerr"
end
puts "daemon=#{err},#{dlog.join(',')}"

prev_dep = Warning[:deprecated]
Warning[:deprecated] = !prev_dep
toggled = Warning[:deprecated]
Warning[:deprecated] = prev_dep
puts "warn=#{toggled != prev_dep}"

puts "sqrt=#{Integer.sqrt(81)},#{Integer.sqrt(10**30)}"
puts "log2=#{Math.log(1024, 2).round},#{Math.log(2**100, 2).round}"
GC.start(full_mark: true)
puts "gc_ok=true"

# Regression test for emit_poly_ivar_call refactor:
# - TY_CLASS instance_variable_{get,set,defined?} invalid name raises NameError
# - instance_variable_set GC rooting across allocating RHS and bivar_set
# - poly ivar get/set/defined?/remove/instance_variables across Object, Class, Exception, builtins

class CBad; end
class CGood
  @x = 1
end

poly_cls = (1 == 1) ? CBad : CGood.new
[:"@1", :bad, "no_at", "@1bad"].each do |bad|
  [:get, :set, :def].each do |op|
    begin
      case op
      when :get then poly_cls.instance_variable_get(bad)
      when :set then poly_cls.instance_variable_set(bad, 123)
      when :def then poly_cls.instance_variable_defined?(bad)
      end
      puts "#{op}:#{bad}:no_error"
    rescue NameError
      puts "#{op}:#{bad}:NameError"
    end
  end
end

# Direct literal bad ivar names on TY_CLASS (tests compile-time literal TY_CLASS path)
begin
  CBad.instance_variable_get(:"@1")
rescue NameError
  puts "lit_get:NameError"
end
begin
  CBad.instance_variable_set(:bad, 1)
rescue NameError
  puts "lit_set:NameError"
end
begin
  CBad.instance_variable_defined?("nope")
rescue NameError
  puts "lit_def:NameError"
end

# GC rooting across instance_variable_set on TY_CLASS and TY_POLY
def mk_str(i)
  s = +"val_#{i}_"
  s << ("x" * 64)
  s
end

class Holder
  attr_accessor :a
end

objs = [CGood, Holder.new, StandardError.new("e"), +"str"]
50.times do |i|
  v = mk_str(i)
  r1 = CGood.instance_variable_set(:@dyn, v)
  raise "mismatch1" unless r1 == v
  objs.each do |o|
    v2 = mk_str(i + 100)
    r2 = o.instance_variable_set(:@p, v2)
    raise "mismatch2" unless r2 == v2
  end
end
puts CGood.instance_variable_get(:@dyn).start_with?("val_49_")
puts objs.map { |o| o.instance_variable_defined?(:@p) }.inspect
puts objs.map { |o| o.instance_variable_get(:@p).start_with?("val_149_") }.inspect
puts objs[1].instance_variables.inspect
puts objs[1].remove_instance_variable(:@p).start_with?("val_149_")
puts objs[1].instance_variable_defined?(:@p)

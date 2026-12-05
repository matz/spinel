# `to_i` on a bare Object or BasicObject instance raises NoMethodError,
# also where the receiver is a parameter that holds other values; it
# returned 0.
def cast_i(value)
  value.to_i rescue nil
end

class Plain; end

p cast_i(Object.new)
p cast_i(Plain.new)
p((BasicObject.new.to_i rescue $!.class))
def cb(v) = (v.to_i rescue $!.class)
p cb(BasicObject.new)
p cast_i("12")
p cast_i(1.9)
p cast_i(nil)
p cast_i(:sym)

obj = Object.new
begin
  obj.to_i
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "XX")
end

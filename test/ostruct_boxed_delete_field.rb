# delete_field and a member writer on a value that may be an OpenStruct or
# another object: the OpenStruct's member leaves (or takes the value), any
# other value raises NoMethodError
require "ostruct"
[OpenStruct.new(a: 1, b: "s"), 5].each do |x|
  p((x.delete_field(:a) rescue [$!.class, $!.message]))
  p((x.delete_field("b") rescue [$!.class, $!.message]))
  p((x.delete_field(:zz) { |*a| [:blk, a] } rescue [$!.class, $!.message]))
  p((x.delete_field(:zz) rescue $!.class))
  begin
    x.zz = 1
    p x.zz
    p((x.yy = [1, 2]))
    p x.to_h
    p x.delete_field(:zz)
  rescue NoMethodError => e
    p [e.message, e.name, e.args]
  end
  p x
end

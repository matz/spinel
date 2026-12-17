# The subclass name in an inherited builtin's Method description is
# supplied at runtime. Keep the rendering live with the captured Method.
[ArgumentError.new, Struct.new(:a).new(1), /x/].each do |obj|
  m = obj.method(:initialize)
  GC.start
  puts m.inspect.sub(/0x\h+/, "X")
end

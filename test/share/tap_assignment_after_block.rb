x = +"old"
begin
  x = (+"new").tap { |s| s << "!"; raise "stop" }
rescue RuntimeError
  p x
end

observe = -> { p x }
x = (+"new").tap { |s| s << "!"; observe.call }
p x

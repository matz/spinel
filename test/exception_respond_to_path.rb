# LoadError#path and SyntaxError#path (Ruby 4.0) are defined by those classes
# only, so respond_to?(:path) is false on any other exception.
class MyLoad < LoadError
  def hi = 1
end

class MySyntax < SyntaxError; end

p RuntimeError.new("x").respond_to?(:path)
begin
  raise "x"
rescue RuntimeError => e
  p e.respond_to?(:path)
end
p LoadError.new.respond_to?(:path)
p SyntaxError.new.respond_to?(:path)
p MyLoad.new.respond_to?(:path)
p MySyntax.new.respond_to?(:path)
p StandardError.new.respond_to?(:path)

mixed = [LoadError.new("a"), RuntimeError.new("b"), MyLoad.new("c"), SyntaxError.new("d"), KeyError.new("e"), MySyntax.new("f")]
mixed.each { |x| p [x.class, x.respond_to?(:path)] }

p LoadError.new("m").path
p SyntaxError.new("m").path
p MyLoad.new("m").path
begin
  RuntimeError.new("x").path
rescue NoMethodError => err
  puts err.message.sub(/0x\h+/, "X")
end

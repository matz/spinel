# module_function in a module body with a rescue or an ensure, its own or a begin's, makes the module's functions
module Tool
  WIDTH = 4
  module_function
  def pad(s) = s.ljust(width)
  def width = WIDTH
ensure
  puts "loaded"
end
p Tool.pad("a"), Tool.width
module Tool
  begin
    module_function
    def twice(s) = pad(s) * 2
    Integer("x")
    def never = 1
  rescue ArgumentError
    puts "no"
  end
end
p Tool.twice("b"), Tool.respond_to?(:never)

module M
  def f = 1
  def g(x) = f + x
  def h = 3
  module_function :f, :g
  private def i = h
rescue ArgumentError => e
  puts e.message
end
p M.f, M.g(1), M.respond_to?(:h)
class C
  include M
  def go = g(5)
end
p C.new.go
begin
  C.new.f
rescue NoMethodError => e
  puts e.message
end
class K
  begin
    module_function
    def never = 1
  rescue NameError => e
    puts e.class
  end
end
p K.method_defined?(:never)

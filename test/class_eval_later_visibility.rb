# A class_eval block that a word or a def stands in, on a class a builder made, a Struct, a nested class or in the
# class's own body, changes the class where it runs: a call before it finds the method as it was.
P1 = Class.new do
  def show = 5
end
p P1.new.show
P1.class_eval do
  private :show
end
p((P1.new.show rescue $!.message))
P2 = Struct.new(:a) do
  def show = 5
end
p P2.new(1).show, P2.new(1).a
P2.class_eval do
  def show = 6
  def a = 9
end
p P2.new(1).show, P2.new(1).a
P3 = Struct.new(:a) do
  def show = 5
end
p P3.new(1).show, P3.new(1).a
P3.class_eval do
  private :show, :a
end
p((P3.new(1).show rescue $!.message), (P3.new(1).a rescue $!.message))
P4 = Class.new do
  def show = 5
end
p P4.new.show
P4.class_eval do
  remove_method :show
end
p((P4.new.show rescue $!.message))
M5 = Module.new do
  def show = 5
end
class K5; include M5; end
p K5.new.show
M5.module_eval do
  def show = 6
end
p K5.new.show
M5.module_eval { private :show }
p((K5.new.show rescue $!.message))
class P6
  def show = 5
end
p P6.new.show
class P6
  class_eval do
    private :show
  end
end
p((P6.new.show rescue $!.message))
P7 = Class.new do
  def show = 5
end
class Q7 < P7; end
p P7.new.show
P7.class_eval do
  private :show
  puts "x"
end
p((P7.new.show rescue $!.message))
P8 = Struct.new(:a)
p P8.new(1).a
class P8
  class_eval do
    private :a
  end
end
p((P8.new(1).a rescue $!.message))
module Out9
  class K9
    def s = 1
  end
end
p Out9::K9.new.s
Out9::K9.class_eval do
  private :s
end
p((Out9::K9.new.s rescue $!.message))
class K10
  attr_reader :s
end
class L10 < K10; end
p L10.new.s
L10.class_eval { private :s }
p((L10.new.s rescue $!.message), K10.new.s)
class K11
  def s = 1
end
class L11 < K11; end
p L11.new.s
L11.class_eval { private :s }
p((L11.new.s rescue $!.message), K11.new.s)
K11.class_eval do
  def s = 2
end
p((L11.new.s rescue $!.message), K11.new.s, L11.new.send(:s))
class K12
  def s = 1
end
p K12.new.s
K12.class_eval do
  puts "x"
  private :s
  private
  def t = 3
end
p((K12.new.s rescue $!.message), (K12.new.t rescue $!.message))

class T; end
p((T.new.send(:a) rescue $!.class))
p((T.new.public_send(:b) rescue $!.class))
p((T.new.c rescue $!.class))
p((T.new.d rescue $!.class))
p((T.new.e rescue $!.class))
p((T.new.method(:a) rescue $!.class))
class T
  def a = 1
  def b = 1
  define_method(:c) { 1 }
  attr_reader :d
  def zz = 1
  alias e zz
end

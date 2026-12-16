# A def a class_eval block wraps in begin ... end, in parentheses or under a
# condition defines the method, on a builtin class and on a class of the
# program's alike, and a value class_eval beside a statement one.
String.class_eval do
  begin def bar = :b end
end
p "h".bar
String.class_eval do
  (def bar2 = :b2)
end
p "h".bar2
def go
  String.class_eval do
    begin def bar3 = :b3 end
  end
  p "h".bar3
end
go
class K; end
K.class_eval do
  begin def bar = :kb end
  (def baz = :kz; def qux = :kq)
end
p K.new.bar, K.new.baz, K.new.qux
x = Integer.class_eval do
  begin def twice = self * 2 end
end
p x, 4.twice
String.class_eval do
  if ARGV.empty? then def bar = :b end
end
p "h".bar
String.class_eval do
  unless ARGV.empty?
    def bar9 = :x
  else
    def bar9 = :y
  end
end
p "h".bar9

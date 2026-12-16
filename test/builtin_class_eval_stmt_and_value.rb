# A class_eval of defs on a builtin class as a statement beside one whose
# value is read.
String.class_eval do
  def bar2 = :b2
end
x = String.class_eval do
  def bar3 = :b3
end
p x
p "h".bar2, "h".bar3

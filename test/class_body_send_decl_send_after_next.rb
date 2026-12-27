# A def after a statement that may leave the class_eval block (next if) may
# never run: Spinel keeps the rewrite.
Module.class_eval do
  next if true
  def send(*a) = nil
end
class A
  send(:attr_accessor, :v)
end
a = A.new
a.v = 5
p a.v

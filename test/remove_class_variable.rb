# remove_class_variable answers the variable's value and leaves it unset:
# a read after it raises NameError, class_variable_defined? is false, a later
# write sets it again, and removing an unset one raises NameError. (A method
# that read the variable is not called before the remove here: CRuby 4.0.10
# crashes reading it again through that method's cache.)
class K
  @@x = 1
  def self.r = @@x
  def self.rm = remove_class_variable(:@@x)
  def self.set(v) = @@x = v
end
p K.class_variable_get(:@@x)
p K.rm
p K.class_variable_defined?(:@@x)
begin
  K.r
rescue NameError => e
  p e.message
end
begin
  K.rm
rescue NameError => e
  p e.message
end
K.set(7)
p K.r, K.class_variable_defined?(:@@x)
class J
  @@y = :a
  p remove_class_variable(:@@y)
  begin
    remove_class_variable(:@@z)
  rescue NameError => e
    p e.message
  end
end

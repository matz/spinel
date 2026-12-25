# A remove_method in a class method takes the method away, where a class further up has a method body that would undefine
# or remove the name too, run or not.
class Z
  def self.bar
    undef_method(:m)
    nil
  end
end
class A < Z
  def m = "A"
  def self.drop
    remove_method(:m)
    nil
  end
end
def show_m = puts((A.new.m rescue "none"))
show_m
A.drop
show_m

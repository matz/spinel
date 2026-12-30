# A class with more versions of a respond_to? than the compiler chooses among by a cell is asked by its last def, not by a
# respond_to? that Object is given later.
class Many
  def to_a = [1]
  def method_missing(name, *args) = name == :to_a ? [41] : super
end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
class Many; def respond_to?(name, all = false) = false; end
x = Many.new
class Many
  remove_method :to_a
end
p [*x] == [41]
class Object
  def respond_to?(name, all = false) = true
end
p [*x] == [41]

# The lists of the method names go from the nearest ancestor on, and the
# first entry of a name decides: an undef or another visibility in a
# class hides the method of an ancestor. alias_method, undef_method and
# the visibility methods refuse a name that no ancestor has.

def try
  yield
rescue NameError => e
  e.class
end

NAMES = %i[a b c d]
module Given; def a = 1; def b = 2; def c = 3; end
class Wide
  include Given
  def d = 4
  def self.s1 = 1
  def self.s2 = 2
  def self.s3 = 3
end
class Narrow < Wide
  private :a
  undef b
  def c = 33
  private :c
  undef_method :d
  class << self
    undef s1
    private :s2
  end
end
class Below < Narrow; end

# an undef and a private in a subclass hide the method of the ancestor
n = Narrow.new
p Narrow.instance_methods.sort & NAMES, Narrow.public_instance_methods.sort & NAMES
p Narrow.private_instance_methods.sort & NAMES
p n.methods.sort & NAMES, n.public_methods.sort & NAMES, n.private_methods.sort & NAMES
p Below.instance_methods.sort & NAMES, Below.new.methods.sort & NAMES
p Below.private_instance_methods.sort & NAMES
# the superclass keeps its lists
p Wide.instance_methods.sort & NAMES, Wide.new.methods.sort & NAMES

# the class method side
SNAMES = %i[s1 s2 s3]
p Narrow.methods.sort & SNAMES, Narrow.singleton_methods.sort & SNAMES, Narrow.private_methods.sort & SNAMES
p Below.methods.sort & SNAMES, Below.singleton_methods.sort & SNAMES
p Wide.methods.sort & SNAMES, Wide.singleton_methods.sort & SNAMES
p Narrow.singleton_class.instance_methods.sort & SNAMES
p Narrow.singleton_class.private_instance_methods.sort & SNAMES

# the singleton class of an object
o = Wide.new
class << o
  undef d
  private :a
  def e = 5
end
p o.methods.sort & (NAMES + [:e]), o.singleton_methods.sort
p Wide.new.methods.sort & (NAMES + [:e])

# a builtin method of a builtin superclass
class Stack < Array
  undef_method :pop
  private :push
end
p Stack.instance_methods.include?(:pop), Stack.instance_methods.include?(:push)
p Stack.instance_methods.include?(:shift), Stack.new.methods.include?(:pop)
p Stack.private_instance_methods.include?(:push), Array.instance_methods.include?(:pop)

# a name that no ancestor has
class Stack
  p try { alias_method :zz, :nope }, try { undef_method :nope }
  p try { private :nope }, try { public :nope }
  p try { alias_method :old_shift, :shift }, try { alias_method :ini, :initialize }
  p try { alias_method :ic, :initialize_copy }, try { public :shift }
end
class Fault < StandardError
  p try { alias_method :zz, :nope }, try { undef_method :nope }
  p try { alias_method :msg, :message }, try { alias_method :rtm, :respond_to_missing? }
  p try { alias_method :mm, :method_missing }, try { private :full_message }
end
p Fault.new("x").msg
class Ranked
  include Comparable
  p try { alias_method :zz, :nope }, try { protected :nope }
  p try { alias_method :btw, :between? }, try { public :clamp }
end
class Listed
  include Enumerable
  p try { alias_method :zz, :nope }, try { undef_method :nope }
  p try { alias_method :slices, :each_slice }, try { undef_method :each_cons }
end
p Listed.instance_methods.include?(:each_cons), Listed.instance_methods.include?(:each_slice)
p Wide.singleton_class.instance_methods.include?(:new), Wide.singleton_class.instance_methods(false).sort

# the private hooks of BasicObject are names of each class
class Stack
  p try { undef_method :singleton_method_added }, try { alias_method :sma, :singleton_method_removed }
  p try { public :singleton_method_undefined }
end
class Plain
  p try { alias_method :sma, :singleton_method_removed }, try { private :singleton_method_added }
end

# a public builtin method of a nearer module hides a private method of a
# later ancestor
class Lower
  class << self
    private
    def map; end
  end
end
class Upper < Lower
  extend Enumerable
end
p Upper.singleton_class.private_instance_methods.include?(:map), Upper.singleton_class.instance_methods.include?(:map)
p Upper.private_methods.include?(:map), Upper.methods.include?(:map), Lower.private_methods.include?(:map)
class Inner
  private
  def map = 1
end
class Outer < Inner
  include Enumerable
end
p Outer.private_instance_methods.include?(:map), Outer.instance_methods.include?(:map)
p Outer.new.private_methods.include?(:map), Inner.private_instance_methods.include?(:map)
p Inner.new.private_methods.include?(:puts), Inner.new.methods.include?(:puts)

# the builtin class methods of a builtin class are at its own entry: a
# private method of a module that the class extends does not hide them
module PrivateIndex
  private
  def [](*) = 1
end
Array.extend(PrivateIndex)
p Array.methods.include?(:[]), Array.private_methods.include?(:[])
class Class
  private
  def sqrt = 1
end
p Integer.singleton_class.private_instance_methods.include?(:sqrt)
p Integer.singleton_class.instance_methods.include?(:sqrt), Integer.singleton_class.instance_methods(false).include?(:sqrt)
p Integer.private_methods.include?(:sqrt), Integer.methods.include?(:sqrt)

# singleton_methods lists the public and the protected methods
class Opened
  def self.x = 1
  def self.y = 2
end
class Guarded < Opened
  class << self
    protected :x
    private :y
  end
end
p Guarded.singleton_methods.include?(:x), Guarded.singleton_methods.include?(:y)
p Guarded.singleton_methods(false).include?(:x)
single = Object.new
def single.z = 1
class << single
  protected :z
  def w = 2
  private :w
end
p single.singleton_methods.sort

# the private methods of Module, and the functions of a builtin module
class CustomModule < Module
  p try { alias_method :af, :append_features }, try { undef_method :included }
  p try { private :prepend_features }, try { alias_method :zz, :nope }
end
class Plain
  p try { alias_method :af, :append_features }
end
class Angle
  include Math
  p try { alias_method :root, :sqrt }, try { public :hypot }, try { alias_method :zz, :nope }
end

# a private method of a builtin class is a name; a method of a builtin
# module itself is not a method of a class that includes the module
class Seeded < Random
  p try { alias_method :dump, :marshal_dump }, try { undef_method :marshal_load }
  p try { alias_method :zz, :nope }
end
class Collected
  include GC
  p try { alias_method :x, :compact }
end

# a private builtin method of a nearer module hides a protected method in
# singleton_methods, and the methods of an extended builtin module are in
# the list
module Far
  protected
  def sqrt; end
end
far = Object.new
far.extend(Far)
p far.singleton_methods.include?(:sqrt)
far.extend(Math)
p far.singleton_methods.include?(:sqrt)
class FarBase
  class << self
    protected
    def sqrt; end
  end
end
class FarSub < FarBase
  extend Math
end
p FarBase.singleton_methods.include?(:sqrt), FarSub.singleton_methods.include?(:sqrt)
ranked = Object.new
ranked.extend(Comparable)
p ranked.singleton_methods.include?(:clamp), ranked.singleton_methods(false).include?(:clamp)
class Stack2 < Array; end
p Stack2.singleton_methods.include?(:try_convert), Stack2.singleton_methods(false)
p Angle.private_instance_methods.include?(:sqrt), Angle.new.private_methods.include?(:hypot)

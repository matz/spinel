# Once its to_a is removed, a value's conversion asks the respond_to?, respond_to_missing? and method_missing that stand
# when it runs: none ahead of its def or after its undef, and the version of the moment where there are several.
def spread(x)
  [*x]
rescue NoMethodError => e
  e.class
end

def join(x)
  [0] + x
rescue TypeError, NoMethodError => e
  e.class
end

# a respond_to? that says no, defined after the remove
class LateNo
  def to_a = [:own]
  def method_missing(name, *args) = name == :to_a ? [:mm] : super
  def inspect = "late no"
end
no = LateNo.new
p spread(no)
class LateNo
  remove_method :to_a
end
p spread(no)
class LateNo
  def respond_to?(name, all = false) = name == :to_a ? false : super
end
p spread(no)

# a respond_to_missing? that says no
class LateMissing
  def to_ary = [:own]
  def method_missing(name, *args) = name == :to_ary ? [:mm] : super
end
missing = LateMissing.new
p join(missing)
class LateMissing
  remove_method :to_ary
end
p join(missing)
class LateMissing
  def respond_to_missing?(name, all = false) = false
end
p join(missing)

# one that says yes, before a method_missing that only raises
class LateYes
  def to_a = [:own]
  def method_missing(name, *args) = super
  def inspect = "late yes"
end
yes = LateYes.new
class LateYes
  remove_method :to_a
end
p spread(yes)
class LateYes
  def respond_to?(name, all = false) = name == :to_a || super
end
p spread(yes)

# a respond_to? that goes away
class Gone
  def to_a = [:own]
  def respond_to?(name, all = false) = name == :to_a ? false : super
  def respond_to_missing?(name, all = false) = true
  def method_missing(name, *args) = name == :to_a ? [:mm] : super
  def inspect = "gone"
end
gone = Gone.new
class Gone
  remove_method :to_a
end
p spread(gone)
class Gone
  undef_method :respond_to?
end
p spread(gone)

# each of them defined again
class Again
  def to_a = [:own]
  def respond_to?(name, all = false) = name == :to_a ? true : super
  def method_missing(name, *args) = name == :to_a ? [:first] : super
  def inspect = "again"
end
again = Again.new
class Again
  remove_method :to_a
end
p spread(again)
class Again
  def respond_to?(name, all = false) = name == :to_a ? false : super
end
p spread(again)
class Again
  def respond_to?(name, all = false) = name == :to_a ? true : super
  def method_missing(name, *args) = name == :to_a ? [:second] : super
end
p spread(again)

# a method_missing that comes last
class LateHook
  def to_a = [:own]
  def respond_to?(name, all = false) = name == :to_a || super
  def inspect = "late hook"
end
hook = LateHook.new
class LateHook
  remove_method :to_a
end
p spread(hook)
class LateHook
  def method_missing(name, *args) = name == :to_a ? [:mm] : super
end
p spread(hook)

# one of Object's, which every class asks from then on
class Plain
  def to_a = [:own]
  def method_missing(name, *args) = name == :to_a ? [:mm] : super
  def inspect = "plain"
end
class Below < Plain; end
plain, below = Plain.new, Below.new
class Plain
  remove_method :to_a
end
p spread(plain), spread(below)
class Object
  def respond_to_missing?(name, all = false) = false
end
p spread(plain), spread(below)

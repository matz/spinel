# const_get and const_defined? with the inherit flag held in a local or
# a parameter: a falsy one searches the receiver's own constants alone,
# as the literal false does.
module Base
  LIMIT = 7
end

module Own
  include Base
  NAME = "own"
end

inherit = false
p((File.const_get(:RDONLY, inherit) rescue $!.message))
p Comparable.const_defined?(:String, inherit)
p((Own.const_get(:LIMIT, inherit) rescue $!.message))
p Own.const_get(:NAME, inherit)
p Own.const_defined?(:LIMIT, inherit)
p Own.const_defined?(:NAME, inherit)

none = nil
p((Own.const_get(:LIMIT, none) rescue $!.message))
p Own.const_defined?(:LIMIT, none)

yes = true
p File.const_get(:RDONLY, yes)
p Comparable.const_defined?(:String, yes)
p Own.const_get(:LIMIT, yes)
p Own.const_defined?(:LIMIT, yes)

def own_string(i) = Comparable.const_defined?(:String, i)
def limit(i) = Own.const_get(:LIMIT, i)

p own_string(false)
p own_string(true)
p own_string(nil)
p own_string(1)
p((limit(false) rescue $!.class))
p limit(true)
p limit(:yes)
p Comparable.const_defined?(:String, false)

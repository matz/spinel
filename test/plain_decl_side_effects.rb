# A class body's include/prepend whose constant-path root runs program code
# must not let lr_rta_past_decls advance the class's first-instance point past it.

$out = []

def inc_mod(k)
  $out << [:inc, k.new.foo]
  Object
end

class IncDyn
  def foo; :early; end
  include inc_mod(self)::Comparable
  def foo; :late; end
end
$out << [:inc, IncDyn.new.foo]

def prep_mod(k)
  $out << [:prep, k.new.foo]
  Object
end

class PrepDyn
  def foo; :early; end
  prepend prep_mod(self)::Comparable
  def foo; :late; end
end
$out << [:prep, PrepDyn.new.foo]

def nested_mod(k)
  $out << [:nested, k.new.foo]
  Object
end

class NestedDyn
  def foo; :early; end
  include nested_mod(self)::Object::Comparable
  def foo; :late; end
end
$out << [:nested, NestedDyn.new.foo]

# Plain constant paths, aliases, defs, and visibility-wrapped attr_reader
# remain valid plain declarations.
class PlainInc
  def <=>(other); 0; end
  include ::Comparable
  include Object::Comparable
  alias cmp <=>
  private attr_reader :secret
  private def helper; :h; end
  def tag; [helper, cmp(self)]; end
end
$out << [:plain, PlainInc.new == PlainInc.new, PlainInc.new.tag]

p $out

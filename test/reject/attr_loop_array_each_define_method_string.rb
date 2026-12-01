# A reopened Array that gives `each` of its own by define_method with the
# name as a String: the class body's loop over its table of names reaches it,
# not the builtin's, so the loop is left as written, and the attr_accessor
# with a name no literal spells is refused.
class Array
  define_method("each") { |&b| b.call(:zz) }
end
class Config
  NAMES = %i[a]
  NAMES.each { |v| attr_accessor v }
  p instance_methods(false).sort
end

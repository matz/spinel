# respond_to? of a name that a superclass undefined: the respond_to_missing?
# of the subclass still answers for it, as CRuby asks the hook.

class UndefInspectBase
  undef_method :inspect
end

class UndefInspectKid < UndefInspectBase
  def respond_to_missing?(_name, _include_private = false) = true
end

p [:undef_inspect_kid, UndefInspectKid.new.respond_to?(:inspect)]
p [:undef_inspect_priv, UndefInspectKid.new.respond_to?(:inspect, true)]
p [:undef_inspect_other, UndefInspectKid.new.respond_to?(:zork)]

class UndefToSBase
  undef_method :to_s
end

class UndefToSKid < UndefToSBase
  def respond_to_missing?(name, _include_private = false) = name == :to_s
end

p [:undef_to_s_kid, UndefToSKid.new.respond_to?(:to_s)]

class UndefHashBase
  undef_method :hash
end

class UndefHashPlain < UndefHashBase; end

p [:undef_hash_no_hook, UndefHashPlain.new.respond_to?(:hash)]

class UndefHashFalse < UndefInspectBase
  def respond_to_missing?(_name, _include_private = false) = false
end

p [:undef_hook_false, UndefHashFalse.new.respond_to?(:inspect)]

class UndefFooBase
  def foo = 1
  undef_method :foo
end

class UndefFooKid < UndefFooBase
  def respond_to_missing?(_name, _include_private = false) = true
end

p [:undef_own_method, UndefFooKid.new.respond_to?(:foo)]

class UndefHashHook < UndefHashBase
  def respond_to_missing?(name, _include_private = false) = name == :hash
end

p [:undef_hash_hook_yes, UndefHashHook.new.respond_to?(:hash)]
p [:undef_hash_hook_inspect, UndefHashHook.new.respond_to?(:inspect)]

class UndefGoneBase
  def self.gone = 1
  singleton_class.send(:undef_method, :gone)
end

class UndefGoneKid < UndefGoneBase
  def self.respond_to_missing?(name, _include_private = false) = name == :gone
end

p [:undef_class_level, UndefGoneKid.respond_to?(:gone)]

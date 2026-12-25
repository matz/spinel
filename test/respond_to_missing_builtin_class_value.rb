# respond_to? on a builtin class or module value asks the program's
# respond_to_missing? of a reopened Class, then Module, as CRuby does.
class Class
  def respond_to_missing?(name, include_private) = name == :zz
end
class Module
  def respond_to_missing?(name, include_private) = name == :mm
end
p Integer.respond_to?(:zz), Integer.respond_to?(:mm), Comparable.respond_to?(:mm)
p Integer.send(:respond_to_missing?, :zz, false)

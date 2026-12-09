# `alias_method m, m` with a name the run time gives, the way a library
# silences CRuby's "method redefined" warning, gives no method a definition
# it did not have: it answers the name as a Symbol where the class has a
# method of it (public, protected or private; a module also finds Object's,
# as CRuby's alias does), and raises NameError where it has none. (Not where
# the program defines a method_added, which an alias runs: that stays refused,
# test/reject/alias_runtime_name_hook.rb.)
class Module
  def silence_redefinition_of_method(method)
    if method_defined?(method) || private_method_defined?(method)
      alias_method method, method
    end
  end

  def self_alias(m)
    alias_method m, m
  end
end

class Foo
  def bar = 1
  silence_redefinition_of_method([:bar, :x][0])
  def bar = 2
  private def baz = 3
  protected def qux = 4
end
module M
  def q = 1
end

p Foo.new.bar
names = [:bar, :baz, :qux, :nope, :to_s, :q]
[Foo, M].each do |k|
  names.each do |x|
    p [k.self_alias(x), k.self_alias(x.to_s)]
  rescue NameError => e
    p [e.class, e.message, e.name]
  end
end
p Foo.silence_redefinition_of_method(names[3])

# The core constants the check reads are the top level's, not a lexical one.
module Sh
  Object = String
  NameError = KeyError
  def self.keep(m) = alias_method(m, m)
end
class Kl
  Class = Module
  def self.keep(m) = alias_method(m, m)
end
[[Sh, :upcase], [Kl, :nope]].each do |k, x|
  p k.keep(x)
rescue ::NameError => e
  p [e.class, e.message, e.name]
end

# A class's own superclass, ancestors, subclasses or included_modules answers on
# a class value known only at run time; a class without one answers as Class does.
module M; end
class R
  include M
  def self.subclasses = super.size
  def self.superclass = 7
  def self.ancestors = super.first(1)
  def self.included_modules = [:own]
end
class E < R
end
class Plain
  include M
end
class Sub < Plain
end
def all(k)
  p k.subclasses, k.superclass, k.ancestors.first(2), k.included_modules.first
end
all(R)
all(E)
all(Plain)
all(Sub)
p E.subclasses, E.superclass
k = Sub
p k.superclass.superclass
p R.new.class.superclass
p Plain.new.class.subclasses

class Railtie
  ABSTRACT = %w(Railtie Engine Application).freeze
  def self.subclasses = super.reject { |k| ABSTRACT.include?(k.name) }
end
class Engine < Railtie
end
class Application < Engine
  p superclass.subclasses.map(&:name)
end

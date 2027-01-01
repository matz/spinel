# (a class method that asks Class's own methods of self needs no copy for a subclass whose method_missing differs)
class Root
  def self.label = "#{name} < #{superclass}"
  def self.kids = subclasses.map(&:name).sort
  def self.via = self.name.size
end
class Base < Root
  def self.method_missing(n, *a)
    "#{name}##{n}#{a}"
  end
  def self.respond_to_missing?(n, p = false) = true
  def self.tag = "#{superclass}/#{name}"
  def self.miss = zork(1)
  def self.both = "#{name} #{zork(2)}"
end
class One < Base
  def initialize(a, b); end
end
class Two < Base
  def self.method_missing(n, *a) = "two #{n} #{name}"
end
class Three < Two; end
class Plain < Root
  def self.name = "plain!"
end
p Base.label, Base.kids, Base.via, Base.tag, Base.miss, Base.both
p One.label, One.kids, One.via, One.tag, One.miss, One.both
p Two.label, Two.kids, Two.via, Two.tag, Two.miss, Two.both
p Three.label, Three.kids, Three.via, Three.tag, Three.miss, Three.both
p Plain.label, Plain.via, Root.label, Root.kids
[Base, One, Two, Three].each { |k| p k.label, k.miss, k.both, k.via, k.tag }

# The lookup of a class method makes no singleton class. A singleton class that
# comes after a lookup, anywhere on the way, changes the answer of the next one.
class Top
  def self.name_of = "Top"
  def self.only_top = "only top of #{name}"
  def self.gone = :gone
end
class Mid < Top; end
class Low < Mid; end

module Extra
  def name_of = "Extra > #{super}"
  def extra = "extra of #{name}"
end
module First
  def name_of = "First > #{super}"
end

def try
  yield
rescue NameError => e
  "#{e.class} #{e.name}"
end

p [Low, Mid, Top].map(&:name_of)
p Low.only_top, try { Low.extra }, Low.respond_to?(:extra)

Mid.extend(Extra)
p [Low, Mid, Top].map(&:name_of)
p Low.extra, Low.respond_to?(:extra), Top.respond_to?(:extra)

def Low.name_of = "Low > #{super}"
p Low.name_of

Low.singleton_class.prepend(First)
p Low.name_of

class Mid
  class << self
    undef_method :gone
  end
end
p try { Low.gone }, try { Mid.gone }, Top.gone, Low.respond_to?(:gone)
class Low
  def self.gone = :back
end
p Low.gone, try { Mid.gone }

# a class with no class method on the way to a builtin module that one extends
class Plain; end
class Under < Plain; end
p try { Under.sqrt(4) }, Under.respond_to?(:sqrt)
Plain.extend(Comparable)
p Under.respond_to?(:clamp), Under.respond_to?(:between?), (Under.singleton_class < Comparable)

# a super is the first question for the singleton class of the receiver
class Step < Top
  def self.name_of = "Step > #{super}"
  def self.new(*) = [:new, super.class]
  def self.name = "(#{super})"
end
class Stepper < Step; end
p Stepper.name_of
class Newer < Step; end
p Newer.new, Newer.name

# modules, and an instance of a subclass of Module
module Tool; end
p try { Tool.run }
module Tool
  def self.run = :run
end
p Tool.run
class Maker < Module
  def made = "made by #{self.class}"
end
made = Maker.new
p made.made, try { made.unmade }
def made.unmade = :now
p made.unmade, made.made

# the class methods of a Struct class come before those of its superclass
Pair = Struct.new(:a, :b)
class Struct
  def self.members = [:parent]
end
class Pairs < Pair; end
p Pair.members, Pairs.members, Pairs.new(1, 2).to_a
class Pairs
  def self.members = [:own] + super
end
p Pairs.members

# BasicObject at the end, and a class with no name
class Bare < BasicObject
  def self.hi = :hi
end
class Barer < Bare; end
p Barer.hi, try { Barer.ho }
anon = Class.new(Low)
p anon.name_of.sub(/#<.*>/, "?"), anon.only_top, try { anon.nothing }

# a copy
class Twin < Top
  def self.mine = "mine of #{name_of}"
end
copy = Twin.dup
p copy.mine, copy.only_top
def copy.more = :more
p copy.more, try { Twin.more }

# the class methods of the class of an object with a singleton class
o = Low.new
def o.me = singleton_class.name_of
p o.me, o.singleton_class.only_top.class
o.singleton_class.define_singleton_method(:own) { :own }
p o.singleton_class.own, try { Low.own }

# no lookup shows a singleton class
class Quiet; end
class Quieter < Quiet; end
Quieter.respond_to?(:nothing)
try { Quieter.nothing }
shown = ObjectSpace.each_object(Class).select { |c| c.singleton_class? }.map(&:inspect)
p shown.include?("#<Class:Quiet>"), shown.include?("#<Class:Quieter>")

# A Proc class_eval runs on a class held in a variable, in a program whose own class has a method named as
# one of the eval forms: that method is its instances', not the class value's
class Base
  class << self
    attr_accessor :order
  end
  def self.go = class_eval { self.order = :go }
  def self.go_with(&b) = class_eval(&b)
end
class E
  def instance_eval = 1
  def instance_exec(*) = 2
end
def run(base, block) = base.class_eval(&block)
def lit(base) = base.module_eval { self.order = :lit }
def blk(base, &b) = base.class_exec(4, &b)
run(Base, proc { self.order = :random })
p Base.order
lit(Base)
p Base.order
blk(Base) { |v| self.order = v }
p Base.order
Base.go
p Base.order
Base.go_with { self.order = :with }
p Base.order
Base.class_eval(&proc { self.order = :const })
p Base.order
[Base, E.new, 3, E].each do |x|
  p run(x, proc { name })
rescue NoMethodError => e
  puts e.message
end
p E.new.instance_eval, E.new.instance_exec(1)
# (a class value where the first calls hand the parameter one, boxed once another hands it an Integer)
def named(x) = x.class_eval { name }
p named(Base)
[E, 3].each do |x|
  p named(x)
rescue NoMethodError => e
  puts e.message
end

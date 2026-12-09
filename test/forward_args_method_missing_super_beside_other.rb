# A `def method_missing(name, ...)` that forwards to a method of the
# program and otherwise calls `super`, beside another class's own
# method_missing: the super reaches only BasicObject's, so the forward is
# rewritten as it is when no other method_missing exists (Active Model's
# AttributeMethods#method_missing).
module AttrMissing
  def method_missing(name, ...)
    name.end_with?("_attr") ? attribute_missing(name, ...) : super
  end

  def attribute_missing(name, *args) = [name, args]
end

class Model
  include AttrMissing
end

class Other
  def method_missing(name, *args) = [:other, name, args]
end

class Base
  def method_missing(name, *args) = [:base, name, args]
end

class Child < Base
  def method_missing(m, ...)
    m == :foo ? [:child, m] : super
  end
end

p Model.new.title_attr
p Model.new.body_attr(1, 2)
begin
  Model.new.nope
rescue NoMethodError => e
  p e.name
end
p Other.new.zz(3)
p Child.new.foo
p Child.new.bar(4, 5)

# the block and keywords of a missing call, through a target of the
# program that takes them
module KwMissing
  def method_missing(name, ...)
    name.end_with?("_kw") ? kw_missing(name, ...) : super
  end

  def kw_missing(name, *args, **kw) = [name, args, kw, block_given? ? yield : :noblk]
end

class KwModel
  include KwMissing
end

p KwModel.new.title_kw { :blk }
p KwModel.new.body_kw(1, k: 2)
p KwModel.new.plain_kw(3)

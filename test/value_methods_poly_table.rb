module Mixable
  def from_mod = :m
  protected def mod_prot = :mp
  private def mod_priv = :mpr
end

class Shape
  attr_reader :methods
  def initialize(m) = @methods = m
end

class Base
  def base_pub = 1
  def to_drop = 2
  protected def base_prot = 3
  private def base_priv = 4
end

class Sub < Base
  include Mixable
  def sub_pub = 5
  protected def sub_prot = 6
  private def sub_priv = 7
  undef_method :to_drop
end

vals = [Shape.new({ a: 1 }), Base.new, Sub.new, nil, true, false, 1, 1.5, :sym, "s", [1], { b: 2 }]

vals.each do |v|
  m = v.methods
  p [v.class, m.class]
  if m.is_a?(Array)
    pm = v.public_methods
    prm = v.private_methods
    p [
      m.include?(:base_pub),
      m.include?(:base_prot),
      m.include?(:base_priv),
      m.include?(:sub_pub),
      m.include?(:sub_prot),
      m.include?(:from_mod),
      m.include?(:mod_prot),
      m.include?(:to_drop),
      pm.include?(:base_prot),
      pm.include?(:sub_prot),
      pm.include?(:mod_prot),
      prm.include?(:base_priv),
      prm.include?(:sub_priv),
      prm.include?(:mod_priv),
      m.uniq.size == m.size,
      pm.uniq.size == pm.size,
      prm.uniq.size == prm.size
    ]
  end
end

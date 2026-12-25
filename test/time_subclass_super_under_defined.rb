# What `defined?` says of an expression holding a Time subclass maker's super.
class A < Time
  def self.at(n) = [defined?([super]), defined?([1, super(n)]), defined?({ a: super })]
end
class B < Time
  def self.at(n) = [defined?(super.year), defined?(!super), defined?(super + 1), defined?(1 + super)]
end
class C < Time
  def self.at(n) = [defined?(x = super), defined?(super && 1)]
end
p A.at(3), B.at(3), C.at(3)

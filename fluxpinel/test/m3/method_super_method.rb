# Method#super_method and UnboundMethod#super_method: the method that super
# reaches, of the program or builtin, or nil.
module M; def go = [:m, *(defined?(super) ? super : nil)]; end
class A; def go = [:a]; def ==(o) = true; end
class B < A; include M; def go = [:b, *super]; def ==(o) = false; def only = 1; end
class C < B; def go = [:c]; end
m = C.new.method(:go)
while m
  p [m.owner, m.call]
  m = m.super_method
end
u = B.instance_method(:go)
p u.super_method.owner, u.super_method.super_method.owner, u.super_method.super_method.super_method
e = B.instance_method(:==)
p e.super_method.owner, e.super_method.super_method.owner, e.super_method.super_method.super_method
p B.new.method(:only).super_method, B.new.method(:==).super_method.super_method.call(1)
class A; def self.k = 1; end
class B; def self.k = 2; end
p B.method(:k).super_method.call, A.method(:k).super_method
o = A.new
def o.go = [:o]
p o.method(:go).super_method.call

# the builtin method of a class under a singleton method of the program
class Labeled
  def self.name = "labeled"
  def self.new = super
  def self.to_s = "Labeled!"
  def self.hash = 1
  def self.own = 1
end
p %i[name new to_s hash].map { |m| Labeled.method(m).super_method.owner }, Labeled.method(:own).super_method
p Labeled.method(:name).super_method.call, Labeled.method(:new).super_method.call.class
class Relabeled < Labeled; def self.name = "again"; end
p Relabeled.method(:name).super_method.call, Relabeled.method(:name).super_method.super_method.owner
class Text < String; def self.new(*) = super; end
p Text.method(:new).super_method.owner
module Tagged; def self.name = "tagged"; end
p Tagged.method(:name).super_method.owner

# the methods that Module, Class and Kernel define
class Forwards
  def self.===(o) = super
  def self.==(o) = super
  def self.<=>(o) = super
  def self.freeze = super
  def self.inspect = super
  def self.<(o) = super
  def self.instance_methods(*) = super
  def self.superclass = super
  def self.object_id = super
  def self.is_a?(k) = super
end
p %i[=== == <=> freeze inspect < instance_methods superclass object_id is_a?].map { |m| Forwards.method(m).super_method.owner }

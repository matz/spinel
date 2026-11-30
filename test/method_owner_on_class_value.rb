# Method#owner of a Method made on a class value the program holds in a
# variable (`model.method(:primary_key)`): the method a class answers on its
# class side, owned by the module an extend gave it or by the class's own
# singleton class where it defines the method itself. A library asks it to
# tell an overridden class method from the one its base has. (A `method`
# on self in a class method a subclass runs binds the base's method: not
# this test's.)
module Scoping
  def default_scope = nil
  def primary_key = "id"
end
class Base
  extend Scoping
  def self.has_default_scope?(model) = model.method(:default_scope).owner != Base.method(:default_scope).owner
  def self.overridden_pk?(model) = model.method(:primary_key).owner != Scoping
  def self.pk_owner(model) = model.method(:primary_key).owner
end
class User < Base; end
class Post < Base
  def self.default_scope = "x"
  def self.primary_key = "pid"
end
p Base.pk_owner(User), Base.pk_owner(Post), Base.pk_owner(Base)
p Base.has_default_scope?(User), Base.has_default_scope?(Post), Base.overridden_pk?(User), Base.overridden_pk?(Post)
[User, Post].each { |k| p Base.pk_owner(k) == Scoping }

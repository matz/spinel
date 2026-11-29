# `child.class_eval do @x = v end` in an `inherited(child)` hook a module
# gives a class by extend: self in the block is the subclass, so each ivar
# is its class-level one, reached through accessors the module defines,
# which the extend puts on the class and its subclasses. `self` in the block
# is the subclass too, and so stands for it in a value. Before, the call was
# refused where the hook was a module's and where the block read self.
class Table
  attr_reader :klass
  def initialize(klass:) = @klass = klass
end
module Core
  def inherited(child)
    super
    child.class_eval do
      @alias_generated = false
      @attribute_names = nil
      @table = Table.new(klass: self)
      @filter ||= nil
      @depth = (@depth || 0) + 1
      note "made"
    end
  end
  def note(s) = (@notes ||= []) << s
  def notes = @notes
  def attribute_names = @attribute_names
  def alias_generated = @alias_generated
  def table = @table
  def filter = @filter
  def depth = @depth
end
class Base
  extend Core
end
class User < Base; end
class Admin < User; end
p User.attribute_names, User.alias_generated, User.filter, User.notes
p User.table.klass, Admin.table.klass
p Base.depth, User.depth, Admin.depth
p Base.table, Base.notes

# a class's own hook whose block reads self
class Metal
  def self.inherited(subclass)
    super
    subclass.class_eval do
      @table = Table.new(klass: self)
      @name_cache = nil
    end
  end
  def self.table = @table
  def self.name_cache = @name_cache ||= name.downcase
end
class Posts < Metal; end
p Posts.table.klass, Posts.name_cache

# `self.class` as the class value: a bare call in the block is the class's,
# and its receiver stays `self.class`; `defined?(self)` names self
class Counter
  def self.ping = @pings = (@pings || 0) + 1
  def self.pings = @pings
  def self.kind = @kind
  def self.asked = @asked
  def seed
    self.class.class_eval do
      @kind = defined?(self)
      @asked = defined?(self.ping)
      ping
    end
  end
end
Counter.new.seed
Counter.new.seed
p Counter.pings, Counter.kind, Counter.asked

# a module's hook setting the subclass's ivars by instance_variable_set, read
# back by instance_variable_get and by the module's own reader
module Tagging
  def inherited(child)
    super
    child.instance_variable_set(:@tag, child.name.downcase)
    child.instance_variable_set(:@seen, child.instance_variable_get(:@seen).to_i + 1)
  end
  def tag = @tag
  def seen = @seen
end
class Root
  extend Tagging
end
class Leaf < Root; end
class Twig < Leaf; end
p Leaf.tag, Twig.tag, Root.tag, Leaf.seen, Twig.instance_variable_get(:@seen)

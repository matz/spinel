# A top-level constant that aliases a namespaced class by its own name
# (Active Support's `HashWithIndifferentAccess = ActiveSupport::
# HashWithIndifferentAccess`) binds no other class: the class's header still
# tells its superclass, so a mixin hook's include in a logger cannot reach it
module Level
  def level = :info
end

module Silence
  def self.included(base)
    base.class_eval do
      include Level unless include?(Level)
    end
  end
end

class Logger
  include Silence
end

module Support
  class Table < Hash
    alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)

    def store_name(k, v) = regular_writer(k.to_s, v)
  end
end

Table = Support::Table

t = Table.new
t.store_name(:a, 1)
p t
p Logger.new.level
p Table.equal?(Support::Table)

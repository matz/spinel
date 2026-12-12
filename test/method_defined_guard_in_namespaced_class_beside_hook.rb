# A guard in a class under a module (Support::Table): the mixin hook's include
# in a logger cannot reach it, as the class's header tells, by its Ruby name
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


t = Support::Table.new
t.store_name(:a, 1)
p t
p Logger.new.level

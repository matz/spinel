# A dead Module macro whose body uses a runtime-name public_send and whose
# alias_method spells its name must stay unreachable beside literal sends,
# literal-Array .each sends, an unreachable instance_methods listing,
# Delegator, and JSON::State#configure.
require "delegate"
require "json"

class Module
  def dead_internal_reader(*attrs)
    attrs.each { |name| dead_internal_define(name, :reader) }
  end

  def dead_internal_accessor(*attrs)
    dead_internal_reader(*attrs)
  end

  alias_method :dead_internal, :dead_internal_accessor

  private

  def dead_internal_define(attr_name, type)
    public_send("attr_#{type}", attr_name)
  end
end

module UnusedHelper
  def self.list_all(klass)
    klass.public_instance_methods
  end
end

class Box
  attr_reader :alpha, :beta

  def initialize(a, b)
    @alpha = a
    @beta = b
  end

  def copy_fields(orig)
    out = []
    %w[alpha beta].each do |slot|
      out << orig.public_send(slot)
    end
    out
  end

  def call_named(m)
    public_send(m)
  end
end

b = Box.new(10, 20)
p b.copy_fields(b)
p b.call_named(:alpha)
p b.call_named(:beta)
d = SimpleDelegator.new(b)
p d.alpha
p JSON::State.new({ indent: "  " }).indent

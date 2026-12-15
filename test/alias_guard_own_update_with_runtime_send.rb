# A Hash subclass that keeps the builtin `[]=` and `update` under guarded
# aliases and defines its own, in a program whose assertion helpers send a
# name the run gives, and whose runner sends each check's name. The
# runner is called from an at_exit block, after the load; an alias of a
# helper and a send over a literal list of names call no helper.
module Asserts
  def assert_operator(o1, op, o2) = puts(o1.__send__(op, o2) ? "ok" : "FAIL #{op}")
  def refute_operator(o1, op, o2) = puts(o1.__send__(op, o2) ? "FAIL #{op}" : "ok")
end

class Checks
  include Asserts
  def initialize(name) = @name = name

  # (named as Thread#run is; it runs from the at_exit block only)
  def run
    send(@name)
  end

  def check_gt = assert_operator(3, :>, 2)
  def check_lt = assert_not_operator(3, :<, 2)
  alias_method :assert_not_operator, :refute_operator

  attr_reader :name, :kind

  # (a hook Ruby calls: the names it sends are the list's)
  def initialize_dup(orig)
    %w(name kind).each do |scope|
      instance_variable_set("@#{scope}", orig.public_send(scope).dup)
    end
    super
  end
end

class Runner
  def self.autorun
    at_exit { Runner.run }
  end

  def self.run
    [:check_gt, :check_lt].each { |n| Checks.new(n).run }
  end
end
Runner.autorun

class HW < Hash
  alias_method :regular_writer, :[]= unless method_defined?(:regular_writer)
  alias_method :regular_update, :update unless method_defined?(:regular_update)

  def []=(k, v)
    regular_writer(k.to_s, v)
  end

  def update(*others, &block)
    others.each { |o| up1(o, block) }
    self
  end

  def up1(other_hash, block)
    if other_hash.is_a? HW
      regular_update(other_hash, &block)
    else
      other_hash.to_hash.each_pair { |k, v| regular_writer(k.to_s, v) }
    end
  end
end

h = HW.new
h[:a] = 1
h.update({ b: 2 })
g = HW.new
g[:a] = 5
g[:c] = 3
h.update(g) { |k, o, n| o + n }
p h
h.update(g)
p h

# The same for a module Object includes, whose method asks super.
module Ext
  def respond_to?(n, *) = n == :ext_zz ? :ext : super
end
class Object; include Ext; end
class Probe
  def self.ask(n) = respond_to?(n)
  def self.mine = 1
  def self.lit = [respond_to?(:ext_zz), respond_to?(:mine), respond_to?(:new), respond_to?(:nope)]
end
class Other
  extend Module.new { def respond_to?(n, *) = n == :mod_zz }
  NM = :mod_zz
  M = respond_to?(NM)
  N = respond_to?(:nope)
end
p Probe.ask(:ext_zz), Probe.ask(:mine), Probe.ask(:nope), Probe.ask(:new), Other::M, Other::N
p Probe.lit

class LocsOther
  def respond_to?(name, all = false) = name == :hit || super
  def include(a, b) = [a, b]
end
class LocsBase
  SCHEMES = %w[http https]
  module Helpers
    def ssl? = "ssl"
  end
  if Object.respond_to?(:deprecate_constant)
    deprecate_constant :SCHEMES
  end
  ::Object.respond_to?(:name)
  include Helpers
  def deny = "denied"
  def self.other = "other kind"
end

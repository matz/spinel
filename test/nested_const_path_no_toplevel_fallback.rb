require "net/http"

class Item
  module Net
    LABEL = "local"
  end

  def self.value
    Net::HTTPNotFound.name
  rescue NameError
    "no class"
  end

  def self.root_value
    ::Net::HTTPNotFound.name
  end

  def self.label
    Net::LABEL
  end

  def self.defined_check
    defined?(Net::HTTPNotFound)
  end
end

module Outer
  class Inner
    def self.tag
      "outer-inner"
    end
  end
end

module Other
  def self.probe
    Other::Inner.tag
  rescue NameError
    "missing"
  end
end

class SubOuter
  include Outer
end

AliasOuter = Outer

p Item.value
p Item.root_value
p Item.label
p Item.defined_check
p Other.probe
p SubOuter::Inner.tag
p AliasOuter::Inner.tag

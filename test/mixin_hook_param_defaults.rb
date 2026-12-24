# A module's included, prepended or extended hook with optional parameters beside the class
module Inc
  def self.included(base, tag = :inc, *rest, mode: base.name.downcase, **opts)
    puts "included #{base} #{tag.inspect} #{rest.inspect} #{mode.inspect} #{opts.inspect}"
  end
end

module Pre
  def self.prepended(base, level = 2)
    puts "prepended #{base} #{level * 10}"
  end
end

module Ext
  class << self
    def extended(base, note: "x")
      puts "extended #{base} #{note}"
    end
  end
end

class Host
  include Inc
  prepend Pre
  extend Ext
end

class Other
  include Inc
end

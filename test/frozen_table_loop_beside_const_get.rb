# const_get hands out the constant itself, whatever its name; a frozen table
# of Symbols stays as written, so the loop over it declares its accessors.
module Declares
  def field(name) = attr_accessor(name)
end

def look(name) = Object.const_get(name)

class Frozen
  extend Declares
  LIST = [:up, :down].freeze
  begin
    look(["Frozen::LIST", "Frozen"][ARGV.size]) << :side
  rescue FrozenError => e
    p e.class
  end
  LIST.each { |name| field(name) }
end

f = Frozen.new
f.up = 1
p f.up, f.down, f.respond_to?(:side), look([:Frozen, :Object][ARGV.size])

# A send of a computed name that passes no argument cannot be const_get, which
# takes a name, and a const_get whose answer is only asked what it is changes
# no object: a class macro in a program with both still reads an unfrozen
# Hash, and an Array made from it, as the source spells them.
COMPAT = { "@id" => "id", "@label" => nil }
RESERVED = COMPAT.keys

class Proxy
  attr_reader :size
  def initialize(size) = @size = size
  def differs?(other, attribute) = size != other.__send__(attribute)
end

def class_named?(name) = Object.const_get(name).is_a?(Class)

module Macros
  def param(name)
    attr_accessor(name) unless RESERVED.include?(name.to_s)
  end
end

class Plugin
  extend Macros
  param :host
  param :port
  param :@id
end

x = Plugin.new
x.host = "h"
x.port = 80
p x.host, x.port
p Plugin.instance_methods(false).sort
p Proxy.new(1).differs?(Proxy.new(2), [:size, :hash][ARGV.size])
p class_named?(["Plugin", "RESERVED"][ARGV.size])

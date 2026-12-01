# A method_missing split's arm whose receiver is an Integer or a Float here
# compiles to the NoMethodError raise, behind the held operands and the
# reason row of a method_missing that calls super. The arm sits in a C
# conditional beside the Integer comparison (and json's Float#finite?).
require "json"

class Names
  def initialize
    @names = []
  end

  def []=(name, value)
    name = check(name)
    first = @names.index(name)
    remove(name, first + 1) if first
  end

  def add(name)
    @names << check(name)
  end

  def check(name)
    name.downcase
  end

  def remove(name, from)
    i = from
    while i < @names.length
      i += 1
    end
  end
end

class Hook
  class Params
    def deep_copy(value)
      if value.is_a?(Hash)
        out = {}
        value.each { |k, v| out[k] = deep_copy(v) }
      end
    end
  end

  class Filter
    def for_action?(action)
      return false if @only && !@only.include?(action)
    end
  end

  def method_missing(name, *args)
    text = name.to_s
    if text.end_with?("_path")
      base = text[0, text.length - 5]
    end
    super
  end
end

h = Names.new
h.add("A")
p h.check("B")
p Hook::Filter.new.for_action?("x")
begin
  Hook.new.zork
rescue NoMethodError => e
  puts e.message
end
puts JSON.generate([1, "a"])

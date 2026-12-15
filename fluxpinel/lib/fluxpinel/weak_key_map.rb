# weak_key_map.rb -- ObjectSpace::WeakKeyMap in Ruby.
#
# Fluxpinel loads this file at the first read of the constant
# (src/load.c). CRuby holds the keys weakly and compares them by eql?
# and hash. The collector of spinel hands out no weak references, so this
# map holds its keys, as ObjectSpace::WeakMap of spinel does.
module ObjectSpace
  class WeakKeyMap
    def initialize
      @values = {}
      @keys = {}
    end

    def [](key) = @values[key]

    def []=(key, value)
      case key
      when nil, true, false, Integer, Float, Symbol
        raise ArgumentError, "WeakKeyMap keys must be garbage collectable"
      end
      @values.delete(@keys.delete(key)) if @keys.key?(key)
      @keys[key] = key
      @values[key] = value
    end

    def key?(key) = @values.key?(key)

    def getkey(key) = @keys[key]

    def delete(key)
      if @values.key?(key)
        @values.delete(@keys.delete(key))
      elsif block_given?
        yield key
      end
    end

    def clear
      @values.clear
      @keys.clear
      self
    end

    def inspect
      "#<ObjectSpace::WeakKeyMap:0x#{object_id.to_s(16).rjust(16, "0")} size=#{@values.size}>"
    end
  end
end

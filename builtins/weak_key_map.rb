# ObjectSpace::WeakKeyMap, spliced by the parser when a program names it, and
# loaded by Fluxpinel at the first read of the constant. CRuby holds the keys
# weakly and compares them by eql? and hash; Spinel's collector hands out no
# weak references, so this map holds its keys, as ObjectSpace::WeakMap does.
module ObjectSpace
  class WeakKeyMap
    # The keys are filed under the hash they had when they were stored, as
    # CRuby files them: a String key changed since is not found, and it is
    # not copied as a Hash copies one.
    def initialize
      @__sp_buckets = {}
    end

    # (CRuby's dup and clone give an empty map)
    def initialize_copy(other)
      initialize
    end

    def [](key)
      entry = __find(key)
      entry && entry[1]
    end

    def []=(key, value)
      case key
      when NilClass, TrueClass, FalseClass, Integer, Float, Symbol
        raise ArgumentError, "WeakKeyMap keys must be garbage collectable"
      end
      if (entry = __find(key))
        entry[0] = key
        entry[1] = value
      else
        (@__sp_buckets[key.hash] ||= []) << [key, value]
      end
      value
    end

    def key?(key) = !__find(key).nil?

    def getkey(key)
      entry = __find(key)
      entry && entry[0]
    end

    def delete(key)
      entry = __find(key)
      if entry
        h = key.hash
        @__sp_buckets[h].delete_if { |other| other.equal?(entry) }
        @__sp_buckets.delete(h) if @__sp_buckets[h].empty?
        entry[1]
      elsif block_given?
        yield key
      end
    end

    def clear
      @__sp_buckets.clear
      self
    end

    private def __find(key)
      bucket = @__sp_buckets[key.hash]
      bucket && bucket.find { |entry| entry[0].equal?(key) || key.eql?(entry[0]) }
    end

    def inspect
      "#<#{self.class}:0x#{object_id.to_s(16).rjust(16, "0")} size=#{@__sp_buckets.each_value.sum(&:size)}>"
    end
  end
end

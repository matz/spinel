# chain.rb -- Enumerator::Chain in Ruby.
#
# The chain of the spinel runtime is an Array of the values of its sources,
# which has no end for an endless source. The first read of the constant
# Enumerator::Chain loads this file (src/global.c). `chain` of an Enumerable
# object and `+` of an Enumerator make `Enumerator::Chain.new(self, *others)`
# (src/iter.c). The sources are read at each call of each.

class Enumerator
  class Chain < Enumerator
    undef_method :next, :peek, :next_values, :peek_values, :feed

    def initialize(*sources)
      @__fx_sources = sources
    end

    def each(*args, &blk)
      return to_enum(:each, *args) { self.size } unless blk
      @__fx_sources.each { |s| s.each(*args, &blk) }
      self
    end

    def size
      total = 0
      @__fx_sources.each do |s|
        n = s.respond_to?(:size) ? s.size : nil
        return n unless n.is_a?(Integer)
        total += n
      end
      total
    end

    def with_index(offset = 0)
      return to_enum(:with_index, offset) { self.size } unless block_given?
      i = (offset || 0) - 1
      self.each { |*v| yield(v.size > 1 ? v : v[0], i += 1) }
    end

    def with_object(memo)
      return to_enum(:with_object, memo) { self.size } unless block_given?
      self.each { |*v| yield(v.size > 1 ? v : v[0], memo) }
      memo
    end

    def rewind
      @__fx_sources.reverse_each { |s| s.rewind if s.respond_to?(:rewind) }
      self
    end

    def +(other)
      Chain.new(self, other)
    end

    def inspect
      "#<Enumerator::Chain: #{@__fx_sources.inspect}>"
    end
  end
end

# Enumerator::Lazy as a value, spliced for a program that holds one: returns it
# from a method, stores it, passes it on. A chain forced where it is written is
# compiled into the loop that forces it and needs none of this, so the compiler
# loads the file, and writes `x.lazy` as `Enumerator::Lazy.__sp_of(x)`, only
# where a first run of it met a chain it could not place (lazy_retry_begin,
# desugar_lazy_values).
#
# A Lazy is a source and the stages after it, each one a Lazy of its own that
# keeps the one before it. Forcing one walks the source with a Proc made of the
# stages' blocks. A value comes with whether it packs the values of one yield
# (`yield 1, 2`): as in CRuby, map's block gets them apart, a filter's packed.
class Enumerator
  class Lazy
    include Enumerable

    def self.__sp_of(src)
      return src if Lazy === src
      unless Enumerable === src
        of = case src
             when nil, true, false then src.inspect
             when Module then "#{src.is_a?(Class) ? "class" : "module"} #{src}"
             when Object then "an instance of #{src.class}"
             else "an instance of BasicObject"
             end
        raise NoMethodError.new("undefined method 'lazy' for #{of}", :lazy, [], receiver: src)
      end
      allocate.__sp_init(src, nil, "", nil, nil)
    end

    def self.__sp_not_lazy(x, name)
      x.__sp_absent(name) if x.is_a?(Lazy)
      x
    end

    def __sp_init(src, up, name, fn, n)
      @__sp_src = src
      @__sp_up = up
      @__sp_name = name
      @__sp_fn = fn
      @__sp_n = n
      self
    end

    def __sp_stage(name, fn, n) = Lazy.allocate.__sp_init(@__sp_src, self, name, fn, n)

    def __sp_run(sink)
      up = @__sp_up
      fn = @__sp_fn
      case @__sp_name
      when ""
        src = @__sp_src
        # (a boxed Range up to Float::INFINITY has no walk of its own)
        src = (src.begin..) if src.is_a?(Range) && src.end == Float::INFINITY && src.begin.is_a?(Integer)
        case src
        when Array, Range, Hash
          src.each { |x| sink.call(x, false) }
        else
          src.each { |*a| a.size > 1 ? sink.call(a, true) : sink.call(a[0], false) }
        end
      when "map", "collect"
        up.__sp_run(proc { |x, m| sink.call(m ? fn.call(*x) : fn.call(x), false) })
      when "select", "filter", "find_all"
        up.__sp_run(proc { |x, m| sink.call(x, m) if fn.call(x) })
      when "reject"
        up.__sp_run(proc { |x, m| sink.call(x, m) unless fn.call(x) })
      when "each_slice"
        n = @__sp_n
        part = []
        up.__sp_run(proc { |x, m|
          part << x
          if part.size == n
            full = part
            part = []
            sink.call(full, false)
          end
        })
        sink.call(part, false) unless part.empty?
      when "each_cons"
        n = @__sp_n
        part = []
        up.__sp_run(proc { |x, m|
          part = part.drop(1) if part.size == n
          part += [x]
          sink.call(part, false) if part.size == n
        })
      when "take"
        left = @__sp_n
        return nil if left == 0
        tag = Object.new
        catch(tag) do
          up.__sp_run(proc { |x, m|
            left -= 1
            sink.call(x, m)
            throw tag if left <= 0
          })
        end
      end
      nil
    end

    def map(&b)
      raise ArgumentError, "tried to call lazy map without a block" unless b
      __sp_stage("map", b, nil)
    end

    def collect(&b)
      raise ArgumentError, "tried to call lazy map without a block" unless b
      __sp_stage("collect", b, nil)
    end

    def select(&b)
      raise ArgumentError, "tried to call lazy select without a block" unless b
      __sp_stage("select", b, nil)
    end

    def filter(&b)
      raise ArgumentError, "tried to call lazy select without a block" unless b
      __sp_stage("filter", b, nil)
    end

    def find_all(&b)
      raise ArgumentError, "tried to call lazy select without a block" unless b
      __sp_stage("find_all", b, nil)
    end

    def reject(&b)
      raise ArgumentError, "tried to call lazy reject without a block" unless b
      __sp_stage("reject", b, nil)
    end

    def __sp_count(n)
      return n if n.is_a?(Integer)
      raise TypeError, "no implicit conversion from nil to integer" if n.nil?
      raise TypeError, "no implicit conversion of #{n == true || n == false ? n : n.class} into Integer" unless n.respond_to?(:to_int)
      n.to_int
    end

    def take(n)
      n = __sp_count(n)
      raise ArgumentError, "attempt to take negative size" if n < 0
      __sp_stage("take", nil, n)
    end

    def each_slice(n, &b)
      n = __sp_count(n)
      raise ArgumentError, "invalid slice size" if n <= 0
      l = __sp_stage("each_slice", nil, n)
      return l unless b
      l.each(&b)
      self
    end

    def each_cons(n, &b)
      n = __sp_count(n)
      raise ArgumentError, "invalid size" if n <= 0
      l = __sp_stage("each_cons", nil, n)
      return l unless b
      l.each(&b)
      self
    end

    def each(&b)
      return self unless b
      return @__sp_src.each(&b) unless @__sp_up
      __sp_run(proc { |x, m| m ? b.call(*x) : b.call(x) })
    end

    def lazy = self

    def to_a
      r = []
      __sp_run(proc { |x, m| r << x })
      r
    end

    def force = to_a
    def entries = to_a

    def first(n = (one = true; 1))
      return take(n).to_a unless one
      take(1).to_a[0]
    end

    def size
      up = @__sp_up
      unless up
        src = @__sp_src
        return src.is_a?(Array) || src.is_a?(Hash) || src.is_a?(Range) || src.is_a?(Enumerator) ? src.size : nil
      end
      case @__sp_name
      when "map", "collect" then up.size
      when "each_slice"
        s = up.size
        s && (s == Float::INFINITY ? s : (s + @__sp_n - 1) / @__sp_n)
      when "each_cons"
        s = up.size
        s && (s < @__sp_n ? 0 : s - @__sp_n + 1)
      when "take"
        s = up.size
        s && s < @__sp_n ? s : s && @__sp_n
      end
    end

    def is_a?(k) = k == Enumerator || super
    def kind_of?(k) = is_a?(k)

    def inspect
      return "#<Enumerator::Lazy: #{@__sp_src.inspect}>" unless @__sp_up
      "#<Enumerator::Lazy: #{@__sp_up.inspect}:#{@__sp_name}#{"(#{@__sp_n})" if @__sp_n}>"
    end

    def __sp_absent(name)
      raise NotImplementedError, "Enumerator::Lazy##{name} is not supported on a Lazy held as a value"
    end

    # Without a block these answer a Lazy too
    def cycle(*a, &b) = b ? super : __sp_absent("cycle")
    def reverse_each(*a, &b) = b ? super : __sp_absent("reverse_each")

    # Enumerable's would answer an Array or walk an endless source
    def chunk(*, &b) = __sp_absent("chunk")
    def chunk_while(*, &b) = __sp_absent("chunk_while")
    def collect_concat(*, &b) = __sp_absent("collect_concat")
    def compact(*, &b) = __sp_absent("compact")
    def drop(*, &b) = __sp_absent("drop")
    def drop_while(*, &b) = __sp_absent("drop_while")
    def eager(*, &b) = __sp_absent("eager")
    def each_entry(*, &b) = __sp_absent("each_entry")
    def each_with_index(*, &b) = __sp_absent("each_with_index")
    def filter_map(*, &b) = __sp_absent("filter_map")
    def flat_map(*, &b) = __sp_absent("flat_map")
    def grep(*, &b) = __sp_absent("grep")
    def grep_v(*, &b) = __sp_absent("grep_v")
    def next(*, &b) = __sp_absent("next")
    def next_values(*, &b) = __sp_absent("next_values")
    def peek(*, &b) = __sp_absent("peek")
    def peek_values(*, &b) = __sp_absent("peek_values")
    def rewind(*, &b) = __sp_absent("rewind")
    def slice_after(*, &b) = __sp_absent("slice_after")
    def slice_before(*, &b) = __sp_absent("slice_before")
    def slice_when(*, &b) = __sp_absent("slice_when")
    def take_while(*, &b) = __sp_absent("take_while")
    def uniq(*, &b) = __sp_absent("uniq")
    def with_index(*, &b) = __sp_absent("with_index")
    def with_object(*, &b) = __sp_absent("with_object")
    def zip(*, &b) = __sp_absent("zip")
    def +(other) = __sp_absent("+")
  end
end

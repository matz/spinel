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
# :pair marks the two values a stage makes (with_index), which each packs too,
# and the values of one yield once a filter has handed them on. nil marks a
# yield of no value, which each gives its block as none.
class Enumerator
  class Lazy
    include Enumerable

    # What the block of Lazy.new is given
    class SpinelYielder
      def initialize(sink) = @sink = sink

      def <<(x)
        @sink.call(x, false)
        self
      end

      def yield(*a) = a.size > 1 ? @sink.call(a, true) : @sink.call(a[0], a.empty? ? nil : false)
      def to_proc = proc { |*a| self.yield(*a) }
    end

    def initialize(src, size = nil, &fn)
      raise ArgumentError, "tried to call lazy new without a block" unless fn
      __sp_init(src, nil, "new", fn, size)
    end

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
      @__sp_ext = nil
      @__sp_ran = 0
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
        src = (src.begin..) if src.instance_of?(Range) && src.end == Float::INFINITY && src.begin.is_a?(Integer)
        # (a subclass may have an each of its own)
        if src.instance_of?(Array) || src.instance_of?(Range) || src.instance_of?(Hash)
          src.each { |x| sink.call(x, false) }
        else
          src.each { |*a| a.size > 1 ? sink.call(a, true) : sink.call(a[0], a.empty? ? nil : false) }
        end
      when "new"
        y = SpinelYielder.new(sink)
        src = @__sp_src
        if Enumerable === src
          # (the source's yield answers nil, whatever the block does)
          Lazy.__sp_of(src).__sp_run(proc { |x, m|
            m == true ? fn.call(y, *x) : m.nil? ? fn.call(y) : fn.call(y, x)
            nil
          })
        else
          src.each { |*a|
            fn.call(y, *a)
            nil
          }
        end
      when "map", "collect"
        up.__sp_run(proc { |x, m| sink.call(m ? fn.call(*x) : fn.call(x), false) })
      when "select", "filter", "find_all"
        up.__sp_run(proc { |x, m| sink.call(x, m ? :pair : false) if fn.call(x) })
      when "reject"
        up.__sp_run(proc { |x, m| sink.call(x, m ? :pair : false) unless fn.call(x) })
      when "filter_map"
        up.__sp_run(proc { |x, m|
          v = m ? fn.call(*x) : fn.call(x)
          sink.call(v, false) if v
        })
      when "flat_map", "collect_concat"
        up.__sp_run(proc { |x, m|
          v = m ? fn.call(*x) : fn.call(x)
          if v.is_a?(Lazy)
            v.__sp_run(proc { |y, k| sink.call(y, false) })
          elsif !v.is_a?(Array) && v.respond_to?(:force) && v.respond_to?(:each)
            v.each { |*y| sink.call(y.size > 1 ? y : y[0], y.size > 1) }
          else
            list = __sp_ary(v)
            list = [*list] if list && !list.instance_of?(Array)
            list ? list.each { |y| sink.call(y, false) } : sink.call(v, false)
          end
        })
      when "compact"
        up.__sp_run(proc { |x, m| sink.call(x, m ? :pair : false) unless x.nil? })
      when "uniq"
        seen = {}
        up.__sp_run(proc { |x, m|
          key = fn ? fn.call(x) : x
          unless seen.key?(key)
            seen[key] = true
            sink.call(x, m ? :pair : false)
          end
        })
      when "drop"
        left = @__sp_n
        up.__sp_run(proc { |x, m|
          if left > 0
            left -= 1
          else
            sink.call(x, m ? :pair : false)
          end
        })
      when "drop_while"
        on = false
        up.__sp_run(proc { |x, m|
          on = true unless on || (m ? fn.call(*x) : fn.call(x))
          sink.call(x, m ? :pair : false) if on
        })
      when "take_while"
        tag = Object.new
        catch(tag) do
          up.__sp_run(proc { |x, m|
            throw tag unless m ? fn.call(*x) : fn.call(x)
            sink.call(x, m ? :pair : false)
          })
        end
      when "zip"
        with = @__sp_n.map { |a| __sp_zip_source(a) }
        i = -1
        up.__sp_run(proc { |x, m|
          i += 1
          sink.call([x] + with.map { |a| __sp_zip_at(a, i) }, m ? :pair : false)
        })
      when "chunk_while", "slice_when"
        joins = @__sp_name == "chunk_while"
        part = []
        up.__sp_run(proc { |x, m|
          if part.empty? || (fn.call(part[-1], x) ? true : false) == joins
            part << x
          else
            full = part
            part = [x]
            sink.call(full, false)
          end
        })
        sink.call(part, false) unless part.empty?
      when "grep"
        pat = @__sp_n
        up.__sp_run(proc { |x, m| (fn ? sink.call(fn.call(x), false) : sink.call(x, m ? :pair : false)) if pat === x })
      when "grep_v"
        pat = @__sp_n
        up.__sp_run(proc { |x, m| (fn ? sink.call(fn.call(x), false) : sink.call(x, m ? :pair : false)) unless pat === x })
      when "chunk"
        part = nil
        key = nil
        up.__sp_run(proc { |x, m|
          k = fn.call(x)
          # (only a Symbol is one of the special keys: another value may say it equals them)
          own = k.is_a?(Symbol) && k.to_s.start_with?("_") ? k : nil
          raise "symbols beginning with an underscore are reserved" if own && own != :_alone && own != :_separator
          if part && !k.nil? && own.nil? && key == k
            part << x
          else
            full = part
            was = key
            part = nil
            sink.call([was, full], false) if full
            if own == :_alone
              sink.call([k, [x]], false)
            elsif !k.nil? && own != :_separator
              key = k
              part = [x]
            end
          end
        })
        sink.call([key, part], false) if part
      when "slice_before"
        pat = @__sp_n
        part = []
        up.__sp_run(proc { |x, m|
          # (the first value is asked about too)
          cut = fn ? fn.call(x) : pat === x
          if cut && !part.empty?
            full = part
            part = [x]
            sink.call(full, false)
          else
            part << x
          end
        })
        sink.call(part, false) unless part.empty?
      when "slice_after"
        pat = @__sp_n
        part = []
        up.__sp_run(proc { |x, m|
          part << x
          if fn ? fn.call(x) : pat === x
            full = part
            part = []
            sink.call(full, false)
          end
        })
        sink.call(part, false) unless part.empty?
      when "cycle"
        n = @__sp_n[0]
        n = __sp_count(n) unless n.nil?
        return nil if n && n <= 0
        all = []
        up.__sp_run(proc { |x, m|
          all << [x, m.nil? ? nil : false]
          sink.call(x, m.nil? ? nil : false)
        })
        return nil if all.empty?
        while n.nil? || (n -= 1) > 0
          all.each { |x, m| sink.call(x, m) }
        end
      when "each_entry"
        up.__sp_run(proc { |x, m| sink.call(x, m.nil? ? nil : false) })
      when "+"
        @__sp_ran = 1
        up.__sp_run(sink)
        @__sp_ran = 2
        # (+ asks each of the other, Enumerable or not)
        other = @__sp_n
        other = Lazy.allocate.__sp_init(other, nil, "", nil, nil) unless Lazy === other
        other.__sp_run(sink)
      when "reverse_each"
        up.to_a.reverse_each { |x| sink.call(x, false) }
      when "each_with_object", "with_object"
        memo = @__sp_n
        up.__sp_run(proc { |x, m| sink.call([x, memo], true) })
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
      when "with_index", "each_with_index"
        i = @__sp_n
        up.__sp_run(proc { |x, m|
          at = i
          i = __sp_count(at) + 1
          if fn
            fn.call(x, at)
            sink.call(x, false)
          else
            sink.call([x, at], :pair)
          end
        })
      when "take"
        left = @__sp_n
        return nil if left == 0
        tag = Object.new
        catch(tag) do
          up.__sp_run(proc { |x, m|
            left -= 1
            sink.call(x, m ? :pair : false)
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

    def filter_map(&b)
      raise ArgumentError, "tried to call lazy filter_map without a block" unless b
      __sp_stage("filter_map", b, nil)
    end

    def flat_map(&b)
      raise ArgumentError, "tried to call lazy flat_map without a block" unless b
      __sp_stage("flat_map", b, nil)
    end

    def collect_concat(&b)
      raise ArgumentError, "tried to call lazy flat_map without a block" unless b
      __sp_stage("collect_concat", b, nil)
    end

    def take_while(&b)
      raise ArgumentError, "tried to call lazy take_while without a block" unless b
      __sp_stage("take_while", b, nil)
    end

    def drop_while(&b)
      raise ArgumentError, "tried to call lazy drop_while without a block" unless b
      __sp_stage("drop_while", b, nil)
    end

    def zip(*with, &b)
      return super if b
      of = with.map { |a|
        v = __sp_ary(a) || a
        raise TypeError, "wrong argument type #{a.class} (must respond to :each)" unless v.respond_to?(:each)
        v
      }
      __sp_stage("zip", nil, of)
    end

    def __sp_int_range?(a)
      a.is_a?(Range) && a.begin.is_a?(Integer) && (a.end.nil? || a.end.is_a?(Integer) || a.end == Float::INFINITY)
    end

    # (read one value at a time, through an Enumerator: an Enumerator's own place stays)
    def __sp_zip_source(a)
      return a if a.is_a?(Array) || __sp_int_range?(a)
      Enumerator.new { |y| a.each { |*v| y << (v.size > 1 ? v : v[0]) } }
    end

    def __sp_zip_at(a, i)
      if a.is_a?(Enumerator)
        begin
          return a.next
        rescue StopIteration
          return nil
        end
      end
      return a[i] unless a.is_a?(Range)
      v = a.begin + i
      a.end.nil? || (a.exclude_end? ? v < a.end : v <= a.end) ? v : nil
    end

    # The Array that v is taken as by its to_ary, or nil
    def __sp_ary(v)
      return v if v.is_a?(Array)
      return nil unless v.respond_to?(:to_ary, true)
      a = v.__send__(:to_ary)
      return a if a.nil? || a.is_a?(Array)
      raise TypeError, "can't convert #{v.class} to Array (#{v.class}#to_ary gives #{a.class})"
    end

    def chunk_while(&b)
      raise ArgumentError, "tried to create Proc object without a block" unless b
      __sp_stage("chunk_while", b, nil)
    end

    def slice_when(&b)
      raise ArgumentError, "tried to create Proc object without a block" unless b
      __sp_stage("slice_when", b, nil)
    end

    def compact = __sp_stage("compact", nil, nil)
    def uniq(&b) = __sp_stage("uniq", b, nil)

    def drop(n)
      n = __sp_count(n)
      raise ArgumentError, "attempt to drop negative size" if n < 0
      __sp_stage("drop", nil, n)
    end

    def __sp_count(n)
      return n if n.is_a?(Integer)
      raise TypeError, "no implicit conversion from nil to integer" if n.nil?
      raise TypeError, "no implicit conversion of #{n == true || n == false ? n : n.class} into Integer" unless n.respond_to?(:to_int)
      i = n.to_int
      raise TypeError, "can't convert #{n.class} to Integer (#{n.class}#to_int gives #{i.class})" unless i.is_a?(Integer)
      i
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

    def with_index(offset = 0, &b) = __sp_stage("with_index", b, offset.nil? ? 0 : offset)

    # (with a block it runs at once, and answers what `each` does)
    def each_with_index(&b)
      return __sp_stage("each_with_index", nil, 0) unless b
      i = -1
      return @__sp_src.each { |*a| b.call(a.size > 1 ? a : a[0], i += 1) } unless @__sp_up || @__sp_name == "new"
      __sp_run(proc { |x, m| b.call(x, i += 1) })
      __sp_walked
    end

    def each(&b)
      return self unless b
      src = @__sp_src
      # (an endless Range among other values has no walk for a block handed on)
      return src.each(&b) unless @__sp_up || @__sp_name == "new" || (src.instance_of?(Range) && (src.end.nil? || src.end == Float::INFINITY))
      __sp_run(proc { |x, m| m == true ? b.call(*x) : m.nil? ? b.call : b.call(x) })
      __sp_walked
    end

    # What a walk of every value answers: the object of an each_with_object that is the last stage
    def __sp_walked = @__sp_name == "each_with_object" || @__sp_name == "with_object" ? @__sp_n : nil

    def lazy = self

    def to_a
      r = []
      __sp_run(proc { |x, m| r << x; nil })   # (nil: what Lazy.new's block gets from y.yield)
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
        return @__sp_n.is_a?(Proc) ? @__sp_n.call : @__sp_n if @__sp_name == "new"
        src = @__sp_src
        return src.is_a?(Array) || src.is_a?(Hash) || src.is_a?(Range) || src.is_a?(Enumerator) ? src.size : nil
      end
      case @__sp_name
      when "map", "collect", "with_index", "each_with_index", "zip", "each_with_object", "with_object" then up.size
      when "each_slice"
        s = up.size
        s && (s == Float::INFINITY ? s : (s + @__sp_n - 1) / @__sp_n)
      when "each_cons"
        s = up.size
        s && (s < @__sp_n ? 0 : s - @__sp_n + 1)
      when "drop"
        s = up.size
        s && (s < @__sp_n ? 0 : s - @__sp_n)
      when "take"
        s = up.size
        s && s < @__sp_n ? s : s && @__sp_n
      when "each_entry", "reverse_each" then up.size
      when "+"
        s = up.size
        return s if s.is_a?(Float) && s.infinite?
        return nil unless s.is_a?(Integer)
        n = @__sp_n.respond_to?(:size) ? @__sp_n.size : nil
        return n if n.is_a?(Float) && n.infinite?
        n.is_a?(Integer) ? s + n : nil
      when "cycle"
        n = @__sp_n[0]
        n = __sp_count(n) unless n.nil?
        s = up.size
        return s if s.nil? || s == 0
        return Float::INFINITY if n.nil?
        n <= 0 ? 0 : s * n
      end
    end

    def is_a?(k) = k == Enumerator || super
    def kind_of?(k) = is_a?(k)

    def inspect
      return "#<Enumerator::Lazy: #{@__sp_src.inspect}#{":each" if @__sp_name == "new"}>" unless @__sp_up
      return "#<Enumerator::Lazy: #<Enumerator::Chain: [#{@__sp_up.inspect}, #{@__sp_n.inspect}]>>" if @__sp_name == "+"
      args =
        case @__sp_name
        when "zip", "cycle" then @__sp_n.map { |a| a.inspect }.join(", ")
        when "each_with_object", "with_object", "grep", "grep_v" then @__sp_n.inspect
        else @__sp_n ? @__sp_n.inspect : ""
        end
      "#<Enumerator::Lazy: #{@__sp_up.inspect}:#{@__sp_name}#{"(#{args})" unless args.empty?}>"
    end

    def __sp_absent(name)
      raise NotImplementedError, "Enumerator::Lazy##{name} is not supported on a Lazy held as a value"
    end

    # Without a block these answer a Lazy too
    def each_with_object(memo, &b)
      return __sp_stage("each_with_object", nil, memo) unless b
      __sp_run(proc { |x, m| b.call(x, memo) })
      memo
    end

    def with_object(memo, &b)
      return __sp_stage("with_object", nil, memo) unless b
      __sp_run(proc { |x, m| b.call(x, memo) })
      memo
    end

    def cycle(*a, &b)
      return super if b
      raise ArgumentError, "wrong number of arguments (given #{a.size}, expected 0..1)" if a.size > 1
      __sp_stage("cycle", nil, a)
    end

    def reverse_each(*a, &b)
      return super if b
      a.empty? ? __sp_stage("reverse_each", nil, nil) : __sp_absent("reverse_each")
    end

    def each_entry(*a, &b)
      return __sp_absent("each_entry") unless a.empty?
      return __sp_stage("each_entry", nil, nil) unless b
      __sp_run(proc { |x, m| m.nil? ? b.call : b.call(x) })
      self
    end

    def grep(pattern, &b) = __sp_stage("grep", b, pattern)
    def grep_v(pattern, &b) = __sp_stage("grep_v", b, pattern)

    def chunk(&b) = b ? __sp_stage("chunk", b, nil) : __sp_absent("chunk")

    def slice_before(*a, &b)
      raise ArgumentError, "wrong number of arguments (given #{a.size}, expected #{b ? 0 : 1})" if a.size != (b ? 0 : 1)
      __sp_stage("slice_before", b, a[0])
    end

    def slice_after(*a, &b)
      raise ArgumentError, "both pattern and block are given" if b && !a.empty?
      raise ArgumentError, "wrong number of arguments (given #{a.size}, expected 1)" if !b && a.size != 1
      __sp_stage("slice_after", b, a[0])
    end

    def eager = to_enum(:each) { size }

    # (the place that next and peek read from)
    def __sp_place = @__sp_ext ||= eager
    def next = __sp_place.next
    def next_values = __sp_place.next_values
    def peek = __sp_place.peek
    def peek_values = __sp_place.peek_values

    def rewind
      # (the stages CRuby makes of an Enumerator on the Lazy before ask it; those of a block of their own do not)
      case @__sp_name
      when "" then @__sp_src.rewind if @__sp_src.respond_to?(:rewind)
      when "each_entry", "cycle", "reverse_each", "each_slice", "each_cons", "each_with_object", "with_object" then @__sp_up.rewind
      when "+"
        # (the sides walked so far, the last first)
        @__sp_n.rewind if @__sp_ran > 1 && @__sp_n.respond_to?(:rewind)
        @__sp_up.rewind if @__sp_ran > 0
        @__sp_ran = 0
      end
      @__sp_ext = nil
      self
    end

    def +(other) = __sp_stage("+", nil, other)
  end
end

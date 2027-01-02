# Enumerable, in Ruby, compiled by spinel with the program that uses it.
#
# Each method here is the one definition of that name: the compiler has no
# C emitter and no runtime arm for it. A program that mentions one of these
# names has this file spliced ahead of it (spinel_parse.c), and the analyzer
# rewrites every definition into a top-level function that takes the
# receiver as its first parameter, `self` and the receiverless calls in the
# body becoming that parameter (analyze_desugar.c, desugar_builtins). A call
# `recv.m(args) { }` on an Array, a Hash, a Range, an Enumerator, a class
# that includes Enumerable, or a value only known at run time is rewritten
# into `__enum_m(recv, args) { }`, which the inliner then specializes for
# the receiver's type at that call site, exactly as it does for a yielding
# method the program wrote itself. A method that is never called never
# reaches the generated C.
#
# Write these in the Ruby the compiler compiles: `each` and `yield`, plain
# locals, no reflection. A body that needs an operation Ruby cannot express
# is a case for a C emitter, not for an intrinsic.
#
# A method that answers an Enumerator when called without a block says so
# with `if block_given?` as its last statement, the block arm first: the
# analyzer types a call with a block from that arm and a call without one
# from the other, and the inliner keeps only the arm the call site takes.
#
# What a program's own each gets from its yield is the block's last value
# here. CRuby's callbacks answer nil there, so a block that keeps books ends
# with nil; one that only runs the program's block answers what it answers.
module Enumerable
  def each_with_object(memo)
    if block_given?
      each { |x| yield x, memo }
      memo
    else
      __enum_pairs(map { |x| [x, memo] }, self, memo)
    end
  end

  def tally(hash = nil)
    __no_false(hash, "Hash") unless nil.equal?(hash)
    if hash
      given = Hash === hash ? hash : Hash.try_convert(hash)
      raise TypeError, "no implicit conversion of #{TrueClass === hash ? hash : Kernel === hash ? hash.class : "BasicObject"} into Hash" unless given
      # (Hash's own fetch, []= and try_convert, not a subclass's or the program's: bi_mark_given_hash)
      each { |x| given[x] = __enum_tally_count(given.fetch(x, 0)) + 1; nil }
      given
    else
      counts = {}
      each { |x| counts[x] = counts.fetch(x, 0) + 1; nil }
      counts
    end
  end

  # The first round walks the receiver with its own `each`, keeping what it
  # yields; the later rounds replay those, as CRuby's does. The blockless
  # form answers an Enumerator the emitter builds (#first(n) on an endless
  # one is folded there); the rewrite leaves it there.
  def cycle(n = nil)
    if block_given?
      forever = true
      rounds = 0
      __no_false(n, "Integer") unless nil.equal?(n)
      if n
        forever = false
        rounds = __enum_count_int(n)
      end
      # (a BasicObject has no is_a?: Kernel === self keeps it from the test,
      # and its walk below raises the NoMethodError that names cycle)
      walked = false
      if Kernel === self
        if self.is_a?(Array)
          # an Array is walked again each round, as Array#cycle does (a
          # change to it between rounds shows), while it is not empty: a
          # block that empties it ends the walk
          r = 0
          while !empty? && (forever || r < rounds)
            each { |x| yield x }
            r += 1
          end
          walked = true
        end
      end
      if walked
      elsif forever || rounds > 0
        seen = []
        each do |x|
          seen << x
          yield x
          nil
        end
        unless seen.empty?
          r = 1
          while forever || r < rounds
            seen.each { |x| yield x }
            r += 1
          end
        end
      end
      nil
    else
      __cycle_enum(n)
    end
  end

  def partition
    if block_given?
      yes = []
      no = []
      each { |x| (yield(x) ? yes : no) << x; nil }
      [yes, no]
    else
      __enum_named(each)
    end
  end

  def group_by
    if block_given?
      groups = {}
      each { |x| (groups[yield(x)] ||= []) << x; nil }
      groups
    else
      __enum_named(each)
    end
  end

  def min_by(n = nil)
    if block_given?
      __no_false(n, "Integer") unless nil.equal?(n)
      if n
        # the count's walk is its own method (__nmin_by), so a call without one
        # runs only the walk below
        __nmin_by(__enum_count_int(n), false) { |x| yield x }
      else
        # one walk: the first element's key is taken as it comes, so a
        # receiver that yields once is not read twice, and a leading nil is
        # an element like any other
        best = nil
        best_key = nil
        found = false
        each do |x|
          key = yield x
          if found
            c = key <=> best_key
            raise ArgumentError, "comparison of #{key.class} with #{(best_key.nil? || best_key == true || best_key == false || best_key.is_a?(Numeric) || best_key.is_a?(Symbol)) ? best_key.inspect : best_key.class} failed" if c.nil?
            if c < 0
              best = x
              best_key = key
            end
          else
            best = x
            best_key = key
            found = true
          end
          nil
        end
        best
      end
    else
      n.nil? ? __enum_named(each) : __nmin_by_enum(n, false)
    end
  end

  def max_by(n = nil)
    if block_given?
      __no_false(n, "Integer") unless nil.equal?(n)
      if n
        # the count's walk is its own method (__nmin_by), so a call without one
        # runs only the walk below
        __nmin_by(__enum_count_int(n), true) { |x| yield x }
      else
        # one walk: the first element's key is taken as it comes, so a
        # receiver that yields once is not read twice, and a leading nil is
        # an element like any other
        best = nil
        best_key = nil
        found = false
        each do |x|
          key = yield x
          if found
            c = key <=> best_key
            raise ArgumentError, "comparison of #{key.class} with #{(best_key.nil? || best_key == true || best_key == false || best_key.is_a?(Numeric) || best_key.is_a?(Symbol)) ? best_key.inspect : best_key.class} failed" if c.nil?
            if c > 0
              best = x
              best_key = key
            end
          else
            best = x
            best_key = key
            found = true
          end
          nil
        end
        best
      end
    else
      n.nil? ? __enum_named(each) : __nmin_by_enum(n, true)
    end
  end

  def minmax_by
    if block_given?
      min = nil
      max = nil
      min_key = nil
      max_key = nil
      found = false
      each do |x|
        key = yield x
        if found
          c = key <=> min_key
          raise ArgumentError, "comparison of #{key.class} with #{(min_key.nil? || min_key == true || min_key == false || min_key.is_a?(Numeric) || min_key.is_a?(Symbol)) ? min_key.inspect : min_key.class} failed" if c.nil?
          if c < 0
            min = x
            min_key = key
          end
          c = key <=> max_key
          raise ArgumentError, "comparison of #{key.class} with #{(max_key.nil? || max_key == true || max_key == false || max_key.is_a?(Numeric) || max_key.is_a?(Symbol)) ? max_key.inspect : max_key.class} failed" if c.nil?
          if c > 0
            max = x
            max_key = key
          end
        else
          min = x
          max = x
          min_key = key
          max_key = key
          found = true
        end
        nil
      end
      [min, max]
    else
      __enum_named(each)
    end
  end

  def minmax
    # Unlike minmax_by (whose blockless arm has no key function to apply, so
    # it answers an Enumerator), minmax always computes immediately: with a
    # block, the block IS the comparator (`yield(a, b)`, not `a <=> b`);
    # without one, `<=>` is. Neither arm can be `each` (an Enumerator).
    #
    # One walk with a flag, as min_by and max_by take theirs: a leading nil is
    # an element like any other (`[nil, 3].minmax` raises), and only an empty
    # receiver answers [nil, nil].
    min = nil
    max = nil
    found = false
    if block_given?
      # The comparator's calls run in CRuby's order (enum.c's minmax_ii_i):
      # the elements are taken two at a time and compared with each other,
      # then the lesser with min and the greater with max. A last one with no
      # pair is compared with both.
      last = nil
      paired = true
      each do |x|
        if paired
          last = x
          paired = false
        else
          paired = true
          lo = last
          hi = x
          c = yield(lo, hi)
          __nmin_cmp_fail(lo, hi) if c.nil?
          if c == 0
            hi = lo
          elsif c > 0
            hi = lo
            lo = x
          end
          if found
            c = yield(lo, min)
            __nmin_cmp_fail(lo, min) if c.nil?
            min = lo if c < 0
            c = yield(hi, max)
            __nmin_cmp_fail(hi, max) if c.nil?
            max = hi if c > 0
          else
            min = lo
            max = hi
            found = true
          end
        end
        nil
      end
      if !paired
        if found
          c = yield(last, min)
          __nmin_cmp_fail(last, min) if c.nil?
          min = last if c < 0
          c = yield(last, max)
          __nmin_cmp_fail(last, max) if c.nil?
          max = last if c > 0
        else
          min = last
          max = last
        end
      end
      [min, max]
    else
      each do |x|
        if found
          c = x <=> min
          # CRuby's own message names the ACCUMULATOR's class unconditionally
          # first, the new element's class or inspect second (the mirror of
          # min_by/max_by's message, which names the new element first) --
          # verified against `[1, "a"].minmax` ("comparison of Integer with
          # String failed") and `["a", 1].minmax` ("comparison of String
          # with 1 failed").
          raise ArgumentError, "comparison of #{min.class} with #{(x.nil? || x == true || x == false || x.is_a?(Numeric) || x.is_a?(Symbol)) ? x.inspect : x.class} failed" if c.nil?
          min = x if c < 0
          c = x <=> max
          raise ArgumentError, "comparison of #{max.class} with #{(x.nil? || x == true || x == false || x.is_a?(Numeric) || x.is_a?(Symbol)) ? x.inspect : x.class} failed" if c.nil?
          max = x if c > 0
        else
          min = x
          max = x
          found = true
        end
        nil
      end
      [min, max]
    end
  end

  def filter_map
    if block_given?
      out = []
      each do |x|
        v = yield x
        out << v if v
        nil
      end
      out
    else
      __enum_named(each)
    end
  end

  def flat_map
    if block_given?
      out = []
      each do |x|
        v = yield x
        if v.is_a?(Array)
          out.concat(v)
        elsif v.class.private_method_defined?(:to_ary) || v.class.protected_method_defined?(:to_ary) ||
              v.respond_to?(:to_ary)
          # CRuby splices whatever answers to_ary (rb_check_array_type), an ActiveRecord relation among them.
          # a private or protected to_ary counts too (asked of the class, so
          # a program respond_to?(n) with one parameter still works). A
          # to_ary that answers nil leaves v as one element; any other
          # non-Array is CRuby's TypeError
          a = v.__send__(:to_ary)
          if a.is_a?(Array)
            out.concat(a)
          elsif a.nil?
            out << v
          else
            raise TypeError, "can't convert #{v.class} to Array (#{v.class}#to_ary gives #{a.class})"
          end
        else
          out << v
        end
        nil
      end
      out
    else
      __enum_named(each)
    end
  end

  def count
    if block_given?
      n = 0
      each { |x| n += 1 if yield(x); nil }
      n
    else
      # unreached by the rewrite (desugar_builtin_enum_calls keeps a
      # blockless, argumentless `count` on its typed size emitter), kept
      # correct here for the same reason Enumerable#count itself walks
      # `each` rather than assuming a `size` method exists.
      n = 0
      each { |x| n += 1; nil }
      n
    end
  end

  def any?
    if block_given?
      found = false
      each do |x|
        if yield(x)
          found = true
          break
        end
      end
      found
    else
      # unreached by the rewrite (desugar_builtin_enum_calls keeps a
      # blockless call, and the pattern-argument form, on the typed
      # emitter): a blockless any? asks about each element's own
      # truthiness, not the block's.
      found = false
      each do |x|
        if x
          found = true
          break
        end
      end
      found
    end
  end

  def all?
    if block_given?
      result = true
      each do |x|
        unless yield(x)
          result = false
          break
        end
      end
      result
    else
      result = true
      each do |x|
        unless x
          result = false
          break
        end
      end
      result
    end
  end

  def none?
    if block_given?
      result = true
      each do |x|
        if yield(x)
          result = false
          break
        end
      end
      result
    else
      result = true
      each do |x|
        if x
          result = false
          break
        end
      end
      result
    end
  end

  def one?
    if block_given?
      n = 0
      each do |x|
        n += 1 if yield(x)
        break if n > 1
      end
      n == 1
    else
      n = 0
      each do |x|
        n += 1 if x
        break if n > 1
      end
      n == 1
    end
  end

  def find(ifnone = nil)
    if block_given?
      found = nil
      hit = false
      each do |x|
        if yield(x)
          found = x
          hit = true
          break
        end
      end
      unless nil.equal?(ifnone)
        found = ifnone.call unless hit
      end
      found
    else
      nil.equal?(ifnone) ? __enum_named(each) : __enum_sizeless(each, -> { ifnone.call }, ifnone)
    end
  end

  def rfind(ifnone = nil)
    if block_given?
      # Only an Array reaches this walk, and it reads the array live at each
      # step, as the typed path's loop does: an element the block writes
      # before the walk gets to it is the element the walk sees, and an
      # array the block shrinks is walked from its new end (CRuby's
      # rb_ary_rfind clamps the index the same way)
      found = nil
      hit = false
      i = size
      while i > 0
        i -= 1
        x = self[i]
        if yield(x)
          found = x
          hit = true
          break
        end
        i = size if i > size
      end
      # (the ifnone callable answers when nothing matched, as find's does)
      found = ifnone.call if !hit && !nil.equal?(ifnone)
      found
    else
      to_a.reverse.each
    end
  end

  def find_index
    # An accumulator + break, not `return i if yield(x)`: a `return` inside
    # a block only reaches out of an INLINED copy of this method (a plain C
    # goto within one function). A receiver known only at run time (a poly
    # value, or one an instantiated class might itself answer `each` for)
    # is walked through the generic, non-inlined clone instead, where the
    # block is a real materialized Proc called across an actual function
    # boundary that a goto cannot cross -- `return` silently landed back in
    # the clone's own unconditional trailing `nil` no matter what the block
    # found. `break`'s non-local exit is built to cross that boundary (the
    # same mechanism find/min_by/any? already rely on), so it is exit this
    # is written in.
    if block_given?
      idx = nil
      i = 0
      each do |x|
        if yield(x)
          idx = i
          break
        end
        i += 1
        nil
      end
      idx
    else
      # reached where the block is a value nil at run time (`&b`): the
      # Enumerator, as the blockless call answers (the value-argument form
      # `find_index(v)` stays on its emitter)
      __enum_named(each)
    end
  end

  def each_with_index
    if block_given?
      # (counted ahead of the yield, whose answer is each's: kept in a local, it would be a value of every block)
      i = -1
      each do |x|
        i += 1
        yield x, i
      end
      # (an Enumerator's answers what its each answers, Enumerator#each_with_index)
      __enum_each_answer
    else
      # A fresh `recv`/`j`, not the `if` arm's `self`/`i`: CRuby scopes a
      # method's locals across its whole body, not per `if`/`else` branch, so
      # reusing those names here would make this branch's Enumerator.new
      # capture the SAME method-level locals the `if` arm also assigns --
      # one shared clone scope, one is_cell decision per name, so the capture
      # this branch needs (a heap cell, read through a pointer) would leak
      # into the `if` arm's plain, uncaptured use of them too, even though
      # the two arms never both run for one call. Measured: with the names
      # shared, a typed Array's block form (the hot arm) cost 2-3x an
      # ordinary loop (a fresh GC-allocated cell per outer iteration).
      recv = self
      # (its size is the receiver's, asked when it is, as CRuby's enum_size; nil
      # where there is none. A plain call: a respond_to? here, or the name as a
      # Symbol, is in every copy of this method, the block form's too, and
      # keeps a typed Array from widening late)
      size = lambda do
        recv.size
      rescue NoMethodError => e
        raise unless e.receiver.equal?(recv)
        nil
      end
      # (inspecting as the call, `#<Enumerator: recv:each_with_index>`)
      __enum_as_call(Enumerator.new(size) do |y|
        j = 0
        recv.each do |x|
          y << [x, j]
          j += 1
          nil
        end
        # (Enumerator#each answers what each_with_index answers: the receiver)
        recv
      end, recv, :each_with_index)
    end
  end

  def take_while
    if block_given?
      out = []
      each do |x|
        break unless yield x
        out << __enum_item(self, x)
        nil
      end
      out
    else
      __enum_named(__take_while_enum, self)
    end
  end

  def drop_while
    if block_given?
      out = []
      dropping = true
      each do |x|
        dropping = false if dropping && !yield(x)
        out << x unless dropping
        nil
      end
      out
    else
      __enum_named(__drop_while_enum, self)
    end
  end

  # The blockless take_while / drop_while answer an Enumerator that runs the
  # method with its consumer's block: to_a's answers nil, so take_while stops
  # and drop_while stops dropping at the first element.
  def __take_while_enum
    recv = self
    __enum_as_call(Enumerator.new do |y|
      kept = []
      recv.each do |v|
        break unless y.yield(v)
        kept << v
        nil
      end
      kept
    end, recv, :take_while)
  end

  def __drop_while_enum
    recv = self
    __enum_as_call(Enumerator.new do |y|
      rest = []
      skip = true
      recv.each do |v|
        skip = false if skip && !y.yield(v)
        rest << v unless skip
        nil
      end
      rest
    end, recv, :drop_while)
  end

  # inject and reduce are the same method under two names in CRuby (an
  # `alias`, not a delegation, so overriding one leaves the other alone) --
  # written here as two independent definitions rather than one canonicalized
  # to the other, the same way a user class's own override of just one name
  # leaves the other on Enumerable. Only the arity-0 block form
  # (`inject { |acc, x| ... }`) is a rewrite target: the seeded form
  # (`inject(seed) { }`), the symbol forms (`inject(:+)`, `inject(seed, :+)`)
  # and the bare argless call all have no parameter here, so they stay on the
  # existing arity-checked C emitter (desugar_builtin_enum_calls), the same
  # carve-out find_index/count have for the forms their definitions likewise
  # do not cover.
  def inject
    if block_given?
      # one walk: the first element is the seed as it comes, so #each runs
      # once (a `first` ahead of the walk ran it twice)
      acc = nil
      skip = true
      each do |x|
        if skip
          acc = x
          skip = false
        else
          acc = yield(acc, x)
        end
        nil
      end
      acc
    else
      # unreached by the rewrite (desugar_builtin_enum_calls keeps every
      # blockless call -- the seeded/symbol forms and the bare argless call
      # alike -- on the existing emitter, which already raises this);
      # kept correct here for the same reason the other blockless arms are.
      raise ArgumentError, "wrong number of arguments (given 0, expected 1..2)"
    end
  end

  def reduce
    if block_given?
      # one walk: the first element is the seed as it comes, so #each runs
      # once (a `first` ahead of the walk ran it twice)
      acc = nil
      skip = true
      each do |x|
        if skip
          acc = x
          skip = false
        else
          acc = yield(acc, x)
        end
        nil
      end
      acc
    else
      raise ArgumentError, "wrong number of arguments (given 0, expected 1..2)"
    end
  end

  # Unlike most Enumerable methods here, grep/grep_v are never an Enumerator
  # blockless: both arms compute immediately, `pattern === x` deciding
  # membership and the block (when given) transforming what's kept. Written
  # against `each` and a plain `===`, so any pattern CRuby's `===` accepts
  # (a class, a Range, a Regexp, a value compared by `==`, an object
  # defining its own `===`) works the same way here, without a per-pattern
  # C fold to keep in step.
  def grep(pattern)
    out = []
    if block_given?
      each { |x| out << yield(x) if pattern === x; nil }
    else
      each { |x| out << x if pattern === x; nil }
    end
    out
  end

  def grep_v(pattern)
    out = []
    if block_given?
      each { |x| out << yield(x) unless pattern === x; nil }
    else
      each { |x| out << x unless pattern === x; nil }
    end
    out
  end

  # An optional argument is absent only when it is nil: false is one, which
  # CRuby refuses. The test is on truthiness, so an omitted argument folds
  # it away.
  # min_by(n) / max_by(n) (rev): CRuby's nmin_run. Each key is taken as its
  # element comes (a key block that changes the receiver changes the walk),
  # into a buffer of up to 4n; a full buffer is cut to the n best
  # (__nmin_filter), whose cut key a later key must then beat, so most
  # elements cost one comparison. The kept ones are sorted by key at the end
  # (a few in place, __nmin_sort; equal keys keep their order), reversed for
  # max_by. A count of 0 walks nothing. The receiver itself is only walked,
  # so a call keeps an Array of objects narrowed.
  def __nmin_by(n, rev)
    raise ArgumentError, "negative size (#{n})" if n < 0
    if n == 0
      []
    else
      keys = []
      elems = []
      limit = nil
      limited = false
      each do |x|
        k = yield x
        keep = true
        if limited
          c = k <=> limit
          __nmin_cmp_fail(k, limit) if c.nil?
          keep = rev ? c > 0 : c < 0
        end
        if keep
          keys << k
          elems << x
          # (full at 4n: the buffer grows by one, so its size reaches 4n
          # before any other size whose quarter is n, and no 4n is computed
          # that could overflow)
          if keys.size / 4 == n
            limit = __nmin_filter(keys, elems, n, rev)
            limited = true
          end
        end
        nil
      end
      __nmin_filter(keys, elems, n, rev) if keys.size > n
      # (sort_by takes each element's key once, in order, so j walks keys
      # beside elems; fetch, not keys[j]: a key that could be nil would sort
      # through the checked comparison, where Integer keys compare natively)
      j = -1
      sorted = keys.size <= 16 ? __nmin_sort(keys, elems) : elems.sort_by { j += 1; keys.fetch(j) }
      rev ? sorted.reverse! : sorted
    end
  end

  # The blockless cycle answers an Enumerator that runs the rounds with its
  # consumer's block; the count is checked as it runs.
  def __cycle_enum(n)
    recv = self
    size = lambda do
      # (an object with no size has none to count by; what its size raises is its own)
      each = recv.respond_to?(:size) ? recv.size : nil
      if each.nil? || each == 0
        each
      elsif nil.equal?(n)
        Float::INFINITY
      else
        rounds = __enum_count_int(n)
        rounds > 0 ? each * rounds : 0
      end
    end
    if nil.equal?(n)
      __enum_as_call(Enumerator.new(size) { |y| recv.cycle { |x| y.yield(x) } }, recv, :cycle)
    else
      __enum_as_call(Enumerator.new(size) { |y| recv.cycle(n) { |x| y.yield(x) } }, recv, :cycle, n)
    end
  end

  # The blockless min_by(n) / max_by(n) answer an Enumerator that runs the
  # counted walk with its consumer's block; the count is checked as it runs.
  def __nmin_by_enum(n, rev)
    recv = self
    size = lambda do
      recv.size
    rescue NoMethodError => e
      raise unless e.receiver.equal?(recv)
      nil
    end
    walk = Enumerator.new(size) do |y|
      __no_false(n, "Integer")
      recv.__nmin_by(__enum_count_int(n), rev) { |x| y.yield(x) }
    end
    rev ? __enum_as_call(walk, recv, :max_by, n) : __enum_as_call(walk, recv, :min_by, n)
  end

  # min_by(n) / max_by(n)'s cut, CRuby's nmin_filter: a quickselect over the
  # buffered keys (elems moved alongside) that leaves the n best first --
  # reversed for max_by -- and answers the cut key, the last pivot. The
  # comparisons, and so a comparison's error, run in CRuby's order.
  def __nmin_filter(keys, elems, n, rev)
    left = 0
    right = keys.size - 1
    store = 0
    while true
      piv = left + (right - left) / 2
      t = keys[piv]; keys[piv] = keys[right]; keys[right] = t
      t = elems[piv]; elems[piv] = elems[right]; elems[right] = t
      piv = right
      store = left
      npiv = 1
      i = left
      while i <= right - npiv
        c = keys[i] <=> keys[piv]
        __nmin_cmp_fail(keys[i], keys[piv]) if c.nil?
        if c == 0
          w = right - npiv
          t = keys[i]; keys[i] = keys[w]; keys[w] = t
          t = elems[i]; elems[i] = elems[w]; elems[w] = t
          npiv += 1
        else
          # by its sign, as CRuby's rb_cmpint reads it: negating a key's own
          # `<=>` answer could overflow
          if rev ? c > 0 : c < 0
            t = keys[i]; keys[i] = keys[store]; keys[store] = t
            t = elems[i]; elems[i] = elems[store]; elems[store] = t
            store += 1
          end
          i += 1
        end
      end
      j = store
      i = right
      while right - npiv < i
        if j <= i
          t = keys[i]; keys[i] = keys[j]; keys[j] = t
          t = elems[i]; elems[i] = elems[j]; elems[j] = t
          j += 1
        end
        i -= 1
      end
      break if store <= n && n <= store + npiv
      if n < store
        right = store - 1
      else
        left = store + npiv
      end
    end
    limit = keys[store]
    while keys.size > n
      keys.pop
      elems.pop
    end
    limit
  end

  # min_by(n) / max_by(n)'s kept ones in key order, in place: an insertion
  # sort of the few keys (elems moved alongside), a later equal key after an
  # earlier one, as the stable sort of the positions orders them. Answers
  # elems.
  def __nmin_sort(keys, elems)
    m = keys.size
    i = 1
    while i < m
      k = keys[i]
      x = elems[i]
      j = i - 1
      while j >= 0
        c = k <=> keys[j]
        __nmin_cmp_fail(k, keys[j]) if c.nil?
        break if c >= 0
        keys[j + 1] = keys[j]
        elems[j + 1] = elems[j]
        j -= 1
      end
      keys[j + 1] = k
      elems[j + 1] = x
      i += 1
    end
    elems
  end

  # the ArgumentError <=> raises for a key it cannot order (rb_cmperr)
  def __nmin_cmp_fail(a, b)
    raise ArgumentError, "comparison of #{a.class} with #{(b.nil? || b == true || b == false || b.is_a?(Numeric) || b.is_a?(Symbol)) ? b.inspect : b.class} failed"
  end

  # A count in the Hash given to tally (CRuby refuses a negative Fixnum, and counts on from a negative Bignum)
  def __enum_tally_count(n)
    raise TypeError, "wrong argument type #{nil.equal?(n) ? "nil" : TrueClass === n || FalseClass === n ? n : Kernel === n ? n.class : "BasicObject"} (expected Integer)" unless Integer === n && (n >= 0 || n < -0x4000000000000000)
    n
  end

  def __no_false(opt, what)
    raise TypeError, "no implicit conversion of false into #{what}" if !opt && !opt.nil?
  end
end

# Spinel bundled `set`.
#
# A Set keeps its members in an Array, in insertion order. Elements are
# unique by #hash and #eql? as in CRuby's Set -- a value object that defines
# #eql?/#hash is deduplicated and found by #include? even across distinct
# instances, and 1 and 1.0 are distinct members (1.eql?(1.0) is false). Past
# eight members a Hash beside the Array, whose keys are the members, makes a
# lookup one probe; up to eight the Set compares hashes along the Array, as
# CRuby's Hash keeps a small table flat, since a table costs more than it
# saves there. An identity Set walks its members with #equal? instead. This
# covers the standard Set surface (construction, iteration, membership, set
# algebra, comparison, classify/divide/flatten) rather than every CRuby
# corner.

class Set
  include Enumerable

  # A Set may hold itself (`s.add(s)`), directly or through an Array, a Hash or
  # any object that leads back to it, and #==, #inspect and #flatten all walk
  # their elements. Without a memory of what they are already inside, each of
  # them follows the cycle until the C stack runs out. The runtime keeps that
  # memory for Array and Hash -- a per-fiber path of the objects (or object
  # pairs) the current walk is inside, restored by every non-local exit -- and
  # a Set's walks, which are written in Ruby, join it through these bindings.
  # Each `enter` answers the mark that `leave` takes back, or -1 when the walk
  # is already inside this Set, which is the cue to stop. No `ensure` is
  # needed: a raise, throw or break out of a walk lands on a handler that
  # restores the path to the depth it had when that handler was armed.
  module RecursionGuard
    native_func :enter_inspect, [:any], :int, "sp_poly_recur_enter_inspect"
    native_func :enter_eq, [:any, :any], :int, "sp_poly_recur_enter_eq"
    native_func :enter_flatten, [:any], :int, "sp_poly_recur_enter_flatten"
    native_func :enter_hash, [:any], :int, "sp_poly_recur_enter_hash"
    native_func :leave, [:int], :nil, "sp_poly_recur_leave"
    native_func :exact_string, [:any], :int, "sp_poly_is_exact_string"
  end
  private_constant :RecursionGuard

  # The first insertion gives the Set its own member array.
  NO_MEMBERS = [].freeze
  private_constant :NO_MEMBERS

  # Set[1, 2, 3] builds a Set from the given elements (CRuby's Set.[]).
  def self.[](*args)
    new(args)
  end

  def initialize(enum = nil)
    @data = NO_MEMBERS
    @hashes = nil
    @index = nil
    @ident = false
    @iter = 0
    if enum
      Set.check_enum(enum)
      # materialize first: the operand may be an Enumerator (or any other
      # Enumerable), whose #each is not reachable through a poly slot (#3625)
      # (an Array as it is, as CRuby's each walks it: a program's own
      # Array#to_a is no step of a Set's there)
      src = Set.entries_of(enum)
      if block_given?
        src.each { |x| add(yield(x)) }
      else
        src.each { |x| add(x) }
      end
    end
  end

  # dup and clone must not share the element array with the original. A copy
  # compares its elements as the original does.
  def initialize_copy(orig)
    # (dup copies the ivars: a copy taken inside a walk is not under it)
    @iter = 0
    copy_members_of(orig)
  end

  # The hashes this Set's members joined with and its index (see
  # find_member), and a copy taking both over from the Set it is made of, as
  # CRuby's copy of a Set copies its table: a member changed since it joined
  # stays where it was.
  def member_hashes
    @hashes
  end
  protected :member_hashes

  def member_index
    @index
  end
  protected :member_index

  def copy_members_of(orig)
    from = orig.to_a
    if from.empty?
      install(NO_MEMBERS, nil, nil, orig.compare_by_identity?)
      return self
    end
    idx = orig.member_index
    # (pushed one by one: @data assigned what to_a answers, a copy of @data,
    # would have its type depend on itself and widen to a boxed value)
    members = []
    from.each { |x| members.push(x) }
    install(members, orig.member_hashes.dup, idx ? idx.dup : nil, orig.compare_by_identity?)
    self
  end
  protected :copy_members_of

  def install(members, hashes, idx, ident)
    @data = members
    @hashes = hashes
    @index = idx
    @ident = ident
  end
  private :install

  # compare_by_identity makes the Set find its elements by equal? rather than
  # by eql? and hash, as CRuby's does. Spinel's identity is CRuby's for an
  # object, an Array, a Hash, a Symbol, nil, true and false; a program that
  # may put another kind into a Set beside an identity one is refused at
  # compile time.
  def compare_by_identity
    return self if @ident
    check_frozen
    check_iterating("compare_by_identity during iteration")
    @ident = true
    @index = nil
    @hashes = nil
    self
  end

  def compare_by_identity?
    @ident
  end

  # The members of an identity Set are found by equal?, of any other by hash
  # and then equal? or eql? -- asked of the object looked for, with the
  # member as its argument, as CRuby's table compares the key it is asked
  # for against the one it holds -- as CRuby's Set finds them: through @index past
  # eight members, along @data up to eight. Either way a member changed after
  # it joined is looked for under the hash it had then, until reset: @hashes
  # keeps, beside each member of @data, the hash it joined with. (It is nil
  # for a Set that no member joined yet, has an @index or compares by
  # identity.)
  def find_member(x)
    return @data.any? { |e| e.equal?(x) } if @ident
    idx = @index
    return idx.key?(x) if idx
    !walk_find(x, x.hash).nil?
  end
  private :find_member

  # Where along @data the member that x (whose hash is h) names is, or nil.
  # (A Set with no @hashes is empty, or x's own hash gave it an @index.)
  def walk_find(x, h)
    hs = @hashes
    return nil unless hs
    _i = 0
    n = @data.size
    while _i < n
      if hs[_i] == h
        e = @data[_i]
        if e.equal?(x) || x.eql?(e)
          return _i if _i < @data.size && @data[_i].equal?(e)
          return @data.rindex { |m| m.equal?(e) }
        end
        # (the walk goes on over the Set as an eql? left it)
        return nil if @index || @ident || !@hashes.equal?(hs)
        n = @data.size
        _i += 1 if _i < @data.size && @data[_i].equal?(e)
      else
        _i += 1
      end
    end
    nil
  end
  private :walk_find

  # The hashes the given members have now.
  def hashes_of(members)
    hs = []
    members.each { |m| hs.push(m.hash) }
    hs
  end
  private :hashes_of

  # The member that leaves @data is the one the lookup found: @index maps
  # each member to itself, and the walk stops on it. Float::NAN, which is not
  # eql? to itself, leaves too. The lookup hashes x once; when that hash
  # or an eql? on the way replaces @index (clear, replace, reset,
  # compare_by_identity), the deletion landed in the old index, so x is
  # removed from the Set as it now stands instead.
  def remove_member(x)
    check_frozen
    if @ident
      @data.delete_if { |e| e.equal?(x) } unless @data.empty?
      return
    end
    idx = @index
    if idx
      found = true
      m = idx.delete(x) { found = false }
      unless @index.equal?(idx)
        remove_current(x)
        return
      end
      return unless found
      i = @data.rindex { |e| e.equal?(m) }
    else
      h = x.hash
      if @index || @ident
        remove_current(x, 0, h)
        return
      end
      hs = @hashes
      i = walk_find(x, h)
      if @index || @ident || !@hashes.equal?(hs)
        remove_current(x, 0, h)
        return
      end
      @hashes.delete_at(i) if i
    end
    @data.delete_at(i) if i
  end
  private :remove_member

  # x leaves the Set as it now stands: its hash already ran inside the
  # lookup that replaced @index, and CRuby probes the table that
  # lookup left behind. The member x names is found by eql? asked of
  # x, as a lookup asks it; in walk mode members whose stored hash
  # differs from x's are skipped, as a probe skips them. eql? may
  # itself change the Set, so the scan re-reads @data as it goes and
  # starts over on the Set as it then stands.
  def remove_current(x, attempts = 0, h = nil)
    if @ident
      @data.delete_if { |e| e.equal?(x) } unless @data.empty?
      return
    end
    idx = @index
    if idx
      k = nil
      matched = false
      idx.keys.each do |kk|
        if kk.equal?(x) || x.eql?(kk)
          k = kk
          matched = true
          break
        end
      end
      if @index.equal?(idx)
        if matched
          idx.reject! { |kk, _v| kk.equal?(k) }
          i = @data.rindex { |e| e.equal?(k) }
          @data.delete_at(i) if i
        end
      elsif matched && @index && @index.keys.any? { |kk| kk.equal?(k) }
        @index.reject! { |kk, _v| kk.equal?(k) }
        i = @data.rindex { |e| e.equal?(k) }
        @data.delete_at(i) if i
      elsif attempts < 2
        remove_current(x, attempts + 1, h)
      end
    else
      return if @data.empty?
      if h.nil?
        h = x.hash
        if @index || @ident
          remove_current(x, attempts + 1, h) if attempts < 2
          return
        end
      end
      hs = @hashes
      return unless hs
      _i = 0
      while _i < @data.size
        e = @data[_i]
        if (h.nil? || hs[_i] == h) && (e.equal?(x) || x.eql?(e))
          if @index || @ident || !@hashes.equal?(hs)
            remove_current(x, attempts + 1, h) if attempts < 2
            return
          end
          j = (_i < @data.size && @data[_i].equal?(e)) ? _i : @data.rindex { |m| m.equal?(e) }
          if j
            @data.delete_at(j)
            @hashes.delete_at(j) if @hashes
          end
          return
        end
        if @index || @ident || !@hashes.equal?(hs)
          remove_current(x, attempts + 1, h) if attempts < 2
          return
        end
        _i += 1 if _i < @data.size && @data[_i].equal?(e)
      end
    end
  end
  private :remove_current

  # Up to this many members a Set compares hashes along @data and keeps no
  # @index.
  def walk_size?(n)
    n <= 8
  end
  private :walk_size?

  # A Hash whose keys are the given members, each mapped to itself.
  def index_of(members)
    idx = {}
    members.each { |x| idx[x] = x }
    idx
  end
  private :index_of

  # A new Set of this one's class that compares as it does, holding its
  # members: what CRuby's dup gives the combining operators.
  def same_kind_copy
    return self.class.new(@data).copy_members_of(self) unless @ident
    # (an identity Set's copy stays a Set: compare_by_identity on a value of
    # any Set class is no call the compiler takes)
    r = Set.new
    r.compare_by_identity
    @data.each { |x| r.add(x) }
    r
  end
  private :same_kind_copy

  # A frozen Set refuses every mutation, as CRuby's does: the element array is
  # a private ivar, so freezing the Set itself has to be what the check reads.
  def check_frozen
    raise FrozenError, "can't modify frozen Set: #{inspect}" if frozen?
  end

  # While #each walks the Set (@iter counts the walks it is inside, as
  # CRuby's iter_lev does) no member may join, and nothing may replace or
  # rehash the members: add and add? of a new member, merge, replace, reset
  # and compare_by_identity raise RuntimeError with CRuby's messages. A
  # member the Set already holds may be added again, and delete and clear
  # are allowed, as in CRuby.
  def check_iterating(what)
    raise RuntimeError, what if @iter > 0
  end
  private :check_iterating

  # An unfrozen String joins as a frozen copy, as CRuby's Set (and a Hash, for
  # its keys) takes it: changing the String afterwards changes neither the
  # member nor whether the Set holds it, and the member itself is frozen. A
  # frozen String joins as itself. An identity Set takes every String as
  # itself, as CRuby's does: its members are the objects it was handed. add,
  # add? and map! push through here. The test reads the member back from
  # @data, whose elements are boxed: asked of x, where x is a user object's
  # own type, frozen? would mark that class as one whose instances can be
  # frozen, and guard every store to its ivars.
  def push_member(x, h)
    @data = [] if !@hashes && @data.empty?
    @data.push(x)
    return if @ident
    e = @data[-1]
    @data[-1] = -e if e.is_a?(String) && !e.frozen?
    idx = @index
    if idx
      k = @data[-1]
      idx[k] = k
    elsif !walk_size?(@data.size)
      @index = index_of(@data)
      @hashes = nil
    elsif @hashes
      @hashes.push(h)
    else
      @hashes = [h]
    end
  end
  private :push_member

  # x joins unless the Set holds it already, which the answer tells. Its
  # hash is taken once, before it joins: a Set that joins itself is kept
  # under the hash it had without that member, as CRuby's is.
  def join_member(x)
    if @ident || @index
      return false if find_member(x)
      push_member(x, 0)
    else
      h = x.hash
      return false unless walk_find(x, h).nil?
      push_member(x, h)
    end
    true
  end
  private :join_member

  def add(x)
    check_frozen
    if @iter > 0
      check_iterating("can't add a new item into set during iteration") unless find_member(x)
      return self
    end
    join_member(x)
    self
  end
  alias << add

  # add? returns nil when the element was already present.
  def add?(x)
    check_frozen
    if @iter > 0
      check_iterating("can't add a new item into set during iteration") unless find_member(x)
      return nil
    end
    return nil unless join_member(x)
    self
  end

  def delete(x)
    check_frozen
    remove_member(x)
    self
  end

  # delete? returns nil when the element was absent.
  def delete?(x)
    check_frozen
    return nil unless include?(x)
    remove_member(x)
    self
  end

  def include?(x)
    find_member(x)
  end
  alias member? include?
  alias === include?

  def each
    # CRuby's Set#each answers an Enumerator when called without a block; the
    # yield below would raise LocalJumpError instead (#3624).
    return @data.dup.each unless block_given?
    @iter += 1 unless frozen?
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        yield x
        # A member the block deleted (this one or an earlier one) moved what
        # follows into its place: the walk stays, so that each remaining
        # member is yielded once, as CRuby's walk of its table yields them.
        _i += 1 if _i < @data.size && @data[_i].equal?(x)
      end
    ensure
      @iter -= 1 unless frozen?
    end
    self
  end

  def size
    @data.size
  end
  alias length size

  def empty?
    @data.empty?
  end

  def clear
    check_frozen
    @data = NO_MEMBERS
    @index = nil
    @hashes = nil
    self
  end

  def to_a
    @data.dup
  end

  # CRuby's Set#join: the members' to_a joined. Enumerable has no #join, so a
  # Set read out of a mixed Array fell to Array#join's boxed helper, which
  # rendered it as its inspect text.
  def join(separator = nil)
    to_a.join(separator)
  end

  def map
    return enum_for(:map) { size } unless block_given?
    r = []
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        r.push(yield(x))
        # (the walk stays where a member the block deleted was, as in each)
        _i += 1 if _i < @data.size && @data[_i].equal?(x)
      end
    ensure
      walk_end(walk)
    end
    r
  end
  alias collect map

  # A walk of the Set for a method that takes a block, as each's: until
  # walk_end no member may join. A Set frozen already takes none, and one the
  # block froze has no @iter to set back.
  def walk_begin
    return false if frozen?
    @iter += 1
    true
  end
  private :walk_begin

  def walk_end(walk)
    @iter -= 1 if walk && !frozen?
  end
  private :walk_end

  # In-place block methods (each answers an Enumerator over itself without a
  # block, as CRuby's does). map!/collect! replace the elements (re-deduplicating);
  # keep_if/delete_if always return self; select!/reject! return self when
  # anything changed and nil otherwise (CRuby's Set contract). map! builds a
  # new plain Set and takes it over, so an identity Set compares by eql?
  # afterwards, as CRuby's does.
  def map!
    return enum_for(:map!) { size } unless block_given?
    check_frozen
    t = Set.new
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        t.add(yield(x))
        _i += 1 if _i < @data.size && @data[_i].equal?(x)
      end
    ensure
      walk_end(walk)
    end
    # (the members are replaced, which a walk forbids, only after the block
    # saw them all and the new table is filled, as CRuby's collect! builds
    # its new set before it replaces: an error from a mapped value's hash
    # comes first, then the refusal)
    # (one the block froze cannot count its walk back, and is refused below)
    check_iterating("cannot replace set during iteration") unless frozen?
    @data = NO_MEMBERS
    @index = nil
    @hashes = nil
    @ident = false
    t.each { |v| push_member(v, v.hash) }
    self
  end
  alias collect! map!

  # The filters take a member out as soon as the block has answered for it,
  # as CRuby's do: the block sees the Set shrink, and what it took out before
  # an exception or a break stays out. In a Set of more members than this
  # that would shift the rest once per member, so there the members leave
  # together when the walk ends, however it ends.
  def filter_now?
    @data.size <= 256
  end
  private :filter_now?

  # The member at i leaves: from @index by identity, since its hash may have
  # changed since it joined. No ivar is assigned, so a Set the block froze
  # is still filtered, as CRuby's is.
  def filter_out(i)
    x = @data[i]
    @index.delete_if { |k, _v| k.equal?(x) } if @index
    @hashes.delete_at(i) if @hashes && i < @hashes.size
    @data.delete_at(i)
  end
  private :filter_out

  # The members of gone, in the Set's order, leave together. (One the block
  # itself deleted is not found again and is passed over.)
  def filter_out_all(gone)
    return if gone.empty? || @data.empty?
    out = {}.compare_by_identity
    gone.each { |x| out[x] = true }
    @index.delete_if { |k, _v| out.key?(k) } if @index
    kept = []
    hs = []
    old = @hashes
    _i = 0
    while _i < @data.size
      x = @data[_i]
      unless out.key?(x)
        kept.push(x)
        hs.push(old[_i]) if old && _i < old.size
      end
      _i += 1
    end
    @data.replace(kept)
    old.replace(hs) if old
  end
  private :filter_out_all

  def keep_if
    return enum_for(:keep_if) { size } unless block_given?
    check_frozen
    gone = []
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        out = yield(x) ? false : true
        next unless _i < @data.size && @data[_i].equal?(x)
        if out && filter_now?
          filter_out(_i)
        else
          gone.push(x) if out
          _i += 1
        end
      end
    ensure
      walk_end(walk)
      filter_out_all(gone)
    end
    self
  end

  def delete_if
    return enum_for(:delete_if) { size } unless block_given?
    check_frozen
    gone = []
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        out = yield(x)
        next unless _i < @data.size && @data[_i].equal?(x)
        if out && filter_now?
          filter_out(_i)
        else
          gone.push(x) if out
          _i += 1
        end
      end
    ensure
      walk_end(walk)
      filter_out_all(gone)
    end
    self
  end

  def select!
    return enum_for(:select!) { size } unless block_given?
    check_frozen
    gone = []
    changed = false
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        out = yield(x) ? false : true
        next unless _i < @data.size && @data[_i].equal?(x)
        if out && filter_now?
          filter_out(_i)
          changed = true
        else
          gone.push(x) if out
          _i += 1
        end
      end
    ensure
      walk_end(walk)
      filter_out_all(gone)
    end
    changed || !gone.empty? ? self : nil
  end
  alias filter! select!

  def reject!
    return enum_for(:reject!) { size } unless block_given?
    check_frozen
    gone = []
    changed = false
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        out = yield(x)
        next unless _i < @data.size && @data[_i].equal?(x)
        if out && filter_now?
          filter_out(_i)
          changed = true
        else
          gone.push(x) if out
          _i += 1
        end
      end
    ensure
      walk_end(walk)
      filter_out_all(gone)
    end
    changed || !gone.empty? ? self : nil
  end

  def merge(*enums, **kw)
    # not **nil, which Fluxpinel does not enforce
    raise ArgumentError, "no keywords accepted" unless kw.empty?
    check_frozen
    check_iterating("cannot add to set during iteration")
    enums.each do |enum|
      Set.check_enum(enum)
      # materialize first: a Range (or any other Enumerable) reaching this poly
      # slot does not dispatch #each through it (#3619)
      Set.entries_of(enum).each { |x| add(x) }
    end
    self
  end

  # A Set given to replace is copied, the way it compares included, as
  # CRuby's initialize_copy does.
  def replace(enum)
    check_frozen
    check_iterating("cannot replace set during iteration")
    Set.check_enum(enum)
    if Set === enum
      copy_members_of(enum)
      return self
    end
    @data = NO_MEMBERS
    @index = nil
    @hashes = nil
    Set.elements(enum).each { |x| add(x) }
    self
  end

  # reset looks every member up again under the hash it has now, as CRuby's
  # does: members changed after they joined are found again, and two that
  # have become eql? are one. An identity Set's members do not change.
  def reset
    check_frozen
    check_iterating("reset during iteration")
    return self if @ident
    t = []
    idx = {}
    @data.each do |x|
      next if idx.key?(x)
      idx[x] = x
      t.push(x)
    end
    walk = walk_size?(t.size)
    hs = walk ? hashes_of(t) : nil
    @data = t
    @index = walk ? nil : idx
    @hashes = hs
    self
  end

  def subtract(enum)
    check_frozen
    Set.check_enum(enum)
    elems = Set.elements(enum)
    if @iter == 0 && elems.size >= 16 && (@index || (@ident && !walk_size?(@data.size)))
      remove_members(elems)
    else
      elems.each { |x| remove_member(x) }
    end
    self
  end

  # Many members leave at once. A member named by a builtin operand
  # element (an exact Integer, Float, Symbol, String, nil, true or
  # false, whose hash and eql? run no user code) is taken out of
  # @index as it is met, and @data is rebuilt from @index in one pass
  # instead of shifting once per member. Any other element is removed
  # by remove_member, with @data synced from @index first so its hash
  # and eql? see the live membership: a Set in its own operand hashes
  # what it still holds, and a clear, replace or reset inside hash
  # works on live data. Members are matched through @index, so a
  # member changed after it joined is matched under the hash it joined
  # with, as remove_member matches it. The rebuild runs even when
  # remove_member raises partway, so the Set stays consistent, partly
  # subtracted as CRuby's is. A walk in progress keeps the one-by-one
  # removal, whose shifts the walk already accounts for.
  def remove_members(elems)
    if @ident
      gone = {}.compare_by_identity
      elems.each { |x| gone[x] = true }
      kept = []
      _i = 0
      n = @data.size
      while _i < n
        e = @data[_i]
        kept.push(e) unless gone.key?(e)
        _i += 1
      end
      @data.replace(kept) if kept.size != n
      return
    end
    removed = false
    idx = @index
    begin
      _i = 0
      while _i < elems.size
        x = elems[_i]
        if idx && (Integer === x || Float === x || Symbol === x || NilClass === x || TrueClass === x || FalseClass === x || (String === x && RecursionGuard.exact_string(x) != 0))
          check_frozen
          found = true
          idx.delete(x) { found = false }
          removed = true if found
        else
          if removed
            @data.replace(idx.keys) if idx && @index.equal?(idx)
            removed = false
          end
          remove_member(x)
          idx = @index
        end
        _i += 1
      end
    ensure
      @data.replace(idx.keys) if removed && idx && @index.equal?(idx)
    end
  end
  private :remove_members

  # Enumerable#to_set of a value of several types (the compiler's rewrite of
  # `x.to_set`): one with no Enumerable behind it has no to_set at all, the
  # NoMethodError CRuby raises, where Set.new said "value must be enumerable".
  def self.__sp_to_set(x, &blk)
    unless x.is_a?(Enumerable) || Struct === x
      d = x.nil? ? "nil" : x == true ? "true" : x == false ? "false" : "an instance of #{x.class}"
      raise NoMethodError.new("undefined method 'to_set' for #{d}", :to_set, receiver: x)
    end
    if Range === x
      raise RangeError, "cannot convert endless range to a set" if x.end.equal?(nil)
      raise TypeError, "can't iterate from NilClass" if x.begin.equal?(nil)
    end
    new(x, &blk)
  end

  # `x&.to_set`, which is nil for a nil x.
  def self.__sp_to_set_nav(x, &blk)
    return nil if x.nil?
    __sp_to_set(x, &blk)
  end

  # The combining ops reject a non-enumerable operand with ArgumentError rather
  # than letting the #each/#include? call fail as NoMethodError, matching CRuby.
  def self.check_enum(x)
    # a Range reaching this poly slot answers respond_to?(:each) with false,
    # though its members are exactly what every caller here iterates (#3619).
    # An Enumerable passes whether or not it has an #each, as CRuby asks for
    # #each_entry: one with none raises NoMethodError for #each when walked.
    raise ArgumentError, "value must be enumerable" unless x.respond_to?(:each) || x.is_a?(Range) || x.is_a?(Enumerable)
    x
  end

  # The members an operand's #each yields, as an Array. Materialized first:
  # a Range, an Enumerator or any other Enumerable reaching this poly slot
  # does not dispatch #each through it (#3619, #3625). An Array is walked as
  # it is and a Set hands over its own members. A program's Enumerable is
  # walked by #each, so a class whose own #to_a answers something else is not
  # asked it, and so is a Struct, or a class with an #each but no Enumerable,
  # which has no #to_a.
  def self.elements(enum)
    return enum if Array === enum
    return enum.to_a if Set === enum
    r = []
    # (one value a step, so no splat to allocate)
    if Range === enum || Hash === enum
      enum.each { |x| r << x }
      return r
    end
    # (a step which yields several values is one member, as each_entry has it)
    enum.each do |*x|
      r << (x.size > 1 ? x : x[0])
      nil # (a truthy value would end a find)
    end
    r
  end

  # The members an operand that goes into a Set gives: CRuby reads an Array's
  # own there, and does not ask a subclass's #each.
  def self.entries_of(enum)
    return [*enum] if Array === enum && !enum.instance_of?(Array)
    elements(enum)
  end

  # Set operators build fresh sets; the operand only needs #include? /#each.
  # The intersection ENUMERATES the operand and keeps what the receiver holds
  # -- so a Hash operand contributes its [key, value] pairs, and the result
  # follows the operand's order, as CRuby's does. Asking the operand for
  # #include? instead read a Hash by key (#3676). Between two Sets CRuby
  # walks the smaller and looks each member up in the other, which tells
  # where either compares by identity: the answer is a plain Set.
  def &(other)
    Set.check_enum(other)
    r = self.class.new
    if Set === other && size < other.size && (@ident || other.compare_by_identity?)
      @data.each { |x| r.add(x) if other.include?(x) }
      return r
    end
    Set.elements(other).each { |x| r.add(x) if include?(x) }
    r
  end
  alias intersection &

  # The union and the difference start from a copy, which compares as this
  # Set does.
  def |(other)
    Set.check_enum(other)
    r = same_kind_copy
    Set.entries_of(other).each { |x| r.add(x) }
    r
  end
  alias union |
  alias + |

  # The difference enumerates the operand too, for the same reason.
  def -(other)
    Set.check_enum(other)
    r = same_kind_copy
    r.subtract(other)
    r
  end
  alias difference -

  # An identity Set's copy takes each member of the operand out if it holds
  # it and in if not, as CRuby's does.
  def ^(other)
    return (self | other) - (self & other) unless @ident || (Array === other && !other.instance_of?(Array))
    Set.check_enum(other)
    r = same_kind_copy
    src = other.is_a?(Set) ? other.to_a : Set.new(other).to_a
    src.each { |x| r.include?(x) ? r.delete(x) : r.add(x) }
    r
  end

  # Two Sets that compare their elements differently are not equal unless
  # both are empty.
  def ==(other)
    return true if self.equal?(other)
    return false unless other.is_a?(Set)
    return false unless size == other.size
    return false if size > 0 && @ident != (Set === other && other.compare_by_identity?)
    mark = RecursionGuard.enter_eq(self, other)
    # A pair already being compared answers "equal", which lets a walk that
    # comes back to it finish. (Two distinct Sets that each hold themselves
    # are not equal, in CRuby either: each is kept under the hash it had
    # before it joined, and the other's lookup of it misses.)
    return true if mark < 0
    r = subset?(other)
    RecursionGuard.leave(mark)
    r
  end
  alias eql? ==

  # Content-based, order-independent: equal sets hash equal (#3069).
  # XOR of the element hashes is commutative, so insertion order is moot.
  def hash
    mark = RecursionGuard.enter_hash(self)
    return 0x3f5b9d7e2c1a4d05 if mark < 0
    h = size
    @data.each { |x| h ^= x.hash }
    RecursionGuard.leave(mark)
    h
  end

  # The containment predicates take a Set and nothing else: CRuby answers
  # ArgumentError("value must be a set") for anything else, where passing an
  # Array reached `other.subset?` and refused to compile at all.
  def self.check_set(x)
    raise ArgumentError, "value must be a set" unless x.is_a?(Set)
    x
  end

  # A larger Set is no subset, and a smaller no superset, before any member
  # is asked: an identity Set may hold two members a plain one holds as one.
  def subset?(other)
    Set.check_set(other)
    return false if size > other.size
    @data.all? { |x| other.include?(x) }
  end
  alias <= subset?

  def superset?(other)
    Set.check_set(other)
    # Walk the operand rather than calling ITS #subset?: the parameter's type
    # is bound from every call site, so a rejected Array argument still had to
    # answer a Set-only method for the program to compile.
    return false if size < other.size
    other.all? { |x| include?(x) }
  end
  alias >= superset?

  def proper_subset?(other)
    Set.check_set(other)
    size < other.size && subset?(other)
  end
  alias < proper_subset?

  def proper_superset?(other)
    Set.check_set(other)
    size > other.size && other.all? { |x| include?(x) }
  end
  alias > proper_superset?

  # By size first, as CRuby's: two Sets of one size compare 0 or not at all.
  def <=>(other)
    return nil unless other.is_a?(Set)
    if size < other.size
      return -1 if subset?(other)
    elsif size > other.size
      return 1 if superset?(other)
    elsif subset?(other)
      return 0
    end
    nil
  end

  # Where either side compares by identity, CRuby walks the smaller Set and
  # asks the other. Only a real Set (Set === other) is asked how it
  # compares: a Set-like object may answer is_a?(Set) with true and have no
  # compare_by_identity?, as ruby/spec's SetSpecs::SetLike does, and CRuby
  # tests the class. Any other operand must be an Enumerable, whose members
  # (a Hash's [key, value] pairs) CRuby tests against this Set
  # (`any?(self)`), and anything else is an ArgumentError.
  def disjoint?(other)
    if Set === other
      unless @ident || other.compare_by_identity?
        @data.each { |x| return false if other.include?(x) }
        return true
      end
      if size < other.size
        @data.each { |x| return false if other.include?(x) }
        return true
      end
    else
      raise ArgumentError, "value must be enumerable" unless other.is_a?(Enumerable) || other.is_a?(Range)
    end
    if Array === other || Range === other || Hash === other
      other = Set.entries_of(other) if Array === other
      other.each { |x| return false if include?(x) }
      return true
    end
    other.each { |*x| return false if include?(x.size > 1 ? x : x[0]) }
    true
  end

  def intersect?(other)
    !disjoint?(other)
  end

  # classify { |x| key } -> { key => Set of members }, each of the
  # receiver's class (a subclass's, as divide's groups are)
  def classify
    return enum_for(:classify) { size } unless block_given?
    # The nil pre-write pins k to a boxed (poly) key; see divide.
    # A while loop, as map! and select! walk @data: in a program where @data
    # is boxed, `@data.each do ... yield ... end` made its block a Proc, and
    # spliced into __to_enum_classify (enum_for above) the yield was refused.
    h = {}
    walk = walk_begin
    begin
      _i = 0
      while _i < @data.size
        x = @data[_i]
        k = nil
        k = yield(x)
        h[k] = self.class.new unless h.key?(k)
        h[k].add(x)
        _i += 1 if _i < @data.size && @data[_i].equal?(x)
      end
    ensure
      walk_end(walk)
    end
    h
  end

  # divide { |x| key } -> Set of member Sets grouped by the block value.
  # divide { |x, y| rel } -> Set of member Sets: two members that hold the
  # relation both ways are in one subset, and so are any two joined by a
  # chain of such pairs (CRuby's union-find form). Without a block, an
  # Enumerator whose block's arity picks the form, as CRuby's.
  def divide(&func)
    return enum_for(:divide) { size } unless block_given?
    divide_by(func)
  end

  # The block's arity is read off a Proc parameter: read off divide's own
  # &func beside the blockless Enumerator return above, the compiler widened
  # divide's value to untyped, and a `map` on that value had no Set arm
  # (Set#map was never emitted) and raised NoMethodError.
  def divide_by(func)
    if func.arity == 2
      # 2-arity: each unordered pair of members is asked once in each
      # direction, the second only when the first held, and no member
      # about itself, in the order CRuby's asks them. parent is a
      # union-find forest over the members' positions.
      a = @data.dup
      n = a.size
      parent = []
      n.times { |i| parent.push(i) }
      i = 0
      while i < n - 1
        j = i + 1
        while j < n
          if func.call(a[i], a[j]) && func.call(a[j], a[i])
            ri = divide_root(parent, i)
            rj = divide_root(parent, j)
            parent[rj] = ri unless ri == rj
          end
          j += 1
        end
        i += 1
      end
      # Each subset is of this Set's class and compares as it does, and
      # the result holds them in the order of their first members, as
      # CRuby's does.
      groups = {}
      res = Set.new
      n.times do |i|
        k = divide_root(parent, i)
        unless groups.key?(k)
          s = @ident ? new_identity_set : self.class.new
          groups[k] = s
          res.add(s)
        end
        groups[k].add(a[i])
      end
      res
    else
      # 1-arity: group by the block value. The nil pre-write pins k to a
      # boxed (poly) key: call sites with different block value types share
      # this body, and a concretely-typed k would collapse them to one type.
      h = {}
      walk = walk_begin
      begin
        _i = 0
        while _i < @data.size
          x = @data[_i]
          k = nil
          k = func.call(x)
          h[k] = self.class.new unless h.key?(k)
          h[k].add(x)
          _i += 1 if _i < @data.size && @data[_i].equal?(x)
        end
      ensure
        walk_end(walk)
      end
      r = Set.new
      h.each_value { |s| r.add(s) }
      r
    end
  end
  private :divide_by

  # An empty Set that compares by identity, for divide's subsets of an
  # identity Set. (A plain Set, as in same_kind_copy: compare_by_identity on
  # a value of any Set class is no call the compiler takes.)
  def new_identity_set
    r = Set.new
    r.compare_by_identity
    r
  end
  private :new_identity_set

  # The position that stands for i's subset in divide's union-find forest.
  def divide_root(parent, i)
    while parent[i] != i
      i = parent[i]
    end
    i
  end
  private :divide_root

  # flatten recursively merges nested Set elements into a flat Set. A Set that
  # holds itself has no flat form, so CRuby raises rather than looping.
  def flatten
    mark = RecursionGuard.enter_flatten(self)
    raise ArgumentError, "tried to flatten recursive Set" if mark < 0
    r = self.class.new
    @data.each do |x|
      if x.is_a?(Set)
        x.flatten.each { |y| r.add(y) }
      else
        r.add(x)
      end
    end
    RecursionGuard.leave(mark)
    r
  end

  # flatten!: in-place flatten; returns self when any nested Set was merged,
  # nil when the set was already flat (CRuby's contract). Rebuilds @data
  # through add rather than assigning flatten.to_a into it -- that write
  # would make @data's inferred type depend on itself (to_a dups @data)
  # and widen the ivar to poly.
  def flatten!
    check_frozen
    nested = false
    @data.each { |x| nested = true if x.is_a?(Set) }
    return nil unless nested
    f = flatten
    @data = NO_MEMBERS
    @index = nil
    @hashes = nil
    # CRuby replaces the Set with the flat one, which compares by eql?
    @ident = false
    f.each { |y| add(y) }
    self
  end

  def inspect
    mark = RecursionGuard.enter_inspect(self)
    return "Set[...]" if mark < 0
    r = "Set[" + @data.map { |x| x.inspect }.join(", ") + "]"
    RecursionGuard.leave(mark)
    r
  end
  alias to_s inspect

  # CRuby gives a direct subclass of Set the methods of this module, which print the class's own name
  # (Fluxpinel includes it into each, fx_class_set_super; a compiled program does not)
  module SubclassCompatible
    def inspect
      mark = RecursionGuard.enter_inspect(self)
      return "#<#{self.class}: {...}>" if mark < 0
      r = "#<#{self.class}: {" + @data.map { |x| x.inspect }.join(", ") + "}>"
      RecursionGuard.leave(mark)
      r
    end
    alias to_s inspect
  end
  private_constant :SubclassCompatible
end

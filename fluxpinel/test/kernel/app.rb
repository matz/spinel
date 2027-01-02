# The kernel of the host build of Fluxpinel (make test-host): a program that
# spinel emits as a library. Fluxpinel links it, runs test/m2 and test/m3 on its
# runtime state, and calls its entries from test/host. CRuby requires
# kernel/fluxpinel_cruby.rb and this file for the answer of test/host.

require_relative "../../kernel/fluxpinel"

module FxKernel
  # $LOAD_PATH as compiled code reads and changes it
  class Paths
    def list = $LOAD_PATH.map { |d| File.basename(d) }
    def push(d) = ($LOAD_PATH << d).size
    def drop(d) = $LOAD_PATH.delete(d)
    def has?(d) = $LOAD_PATH.include?(d)
    def reverse = $LOAD_PATH.reverse!.size
    def mark = ($LOAD_PATH[-1] = "/nodir/mark")

    # a list that the kernel keeps between two calls
    def hold
      @kept = $LOAD_PATH
      nil
    end

    def kept_reverse = @kept.reverse!.size
    def kept_list = @kept.map { |d| File.basename(d) }

    def kept_change
      @kept[0] = "/nodir/changed"
      nil
    end

    def kept_append
      @kept[0] << "_end"
      nil
    end

    # a list that the kernel holds while the script changes $LOAD_PATH
    def held(change)
      lp = $LOAD_PATH
      change.call
      lp << "/nodir/held"
      lp.map { |d| File.basename(d) }.last(3)
    end

    def held_eval(src)
      lp = $LOAD_PATH
      Fluxpinel.eval(src)
      lp << "/nodir/held"
      lp.map { |d| File.basename(d) }.last(3)
    end
  end

  # a directory of $LOAD_PATH whose to_path, compiled, adds another one
  class AddingDir
    def initialize(dir, add) = (@dir, @add = dir, add)

    def to_path
      $LOAD_PATH << @add unless $LOAD_PATH.include?(@add)
      @dir
    end
  end

  class Counter
    attr_reader :name, :n

    def initialize(name)
      @name = name
      @n = 0
    end

    def bump(k) = @n += k

    # optional and rest parameters, which the table of --ext-class holds
    # as a row for each count of arguments
    def step(k = 1, *more) = @n += k + more.size

    def scale(a, b = 2) = @n * a * b

    # a method that yields, and one with a block parameter after an
    # optional one: a script passes its block to them
    def each_n
      i = 0
      while i < @n
        yield i
        i += 1
      end
      self
    end

    def with_n(k = 1, &blk) = blk.call(@n + k)

    # a Proc that a script passes as a plain argument: the kernel calls it
    def apply(pr, v) = pr.call(v)

    # the same with a block of the kernel, with the block of the script,
    # and with k arguments
    def apply_block(pr, v) = pr.call(v) { |x| x + @n }

    # a break in the block of the kernel ends the call of the Proc
    def apply_break(pr, v)
      r = pr.call(v) { |x| break x * 100 }
      [r, @n]
    end

    def apply_with(pr, v, &blk) = pr.call(v, &blk)

    def apply_many(pr, k) = pr.call(*Array.new(k) { |i| i })

    # a dup of a Proc of the script, which the kernel calls and gives as
    # the block
    def apply_dup(pr, v) = pr.dup.call(v)

    def apply_dup_block(pr, blk, v) = pr.call(v, &blk.dup)

    # instance_eval and instance_exec with a block of the script: the
    # block runs with the Counter as self
    def on_self(&blk) = instance_eval(&blk)

    def on_self_with(v, &blk) = instance_exec(v, &blk)

    # the same with the class as self
    def self.on_class(&blk) = instance_eval(&blk)

    # a yield under an ensure clause, which a jump out of the block runs
    def guarded
      yield @n
    ensure
      @n += 100
    end
  end

  # a block that the kernel keeps, and calls after the call that passed it
  class Keeper
    def self.make = new

    def keep(&blk)
      @kept = blk
      self
    end

    def fire(n) = @kept.call(n)

    # the kept block runs with the Keeper as self
    def fire_on_self = instance_eval(&@kept)

    # the block runs in another thread of the kernel
    def in_thread(&blk) = Thread.new { blk.call(1) }.value
  end

  # ivars of several kinds, which a script reads with instance_variable_get
  class Shape
    def initialize(name, w)
      @name = name
      @w = w
      @ratio = w / 2.0
      @tags = ["a", name]
      @sizes = { "w" => w }
      @owner = Counter.new(name)
      @grown = nil
    end

    # @late is set here first, so instance_variables lists it only after
    def grow
      @late = :late
      @grown = @w + 1
    end
  end

  #: (String, Integer) -> Shape
  def self.shape(name, w) = Shape.new(name, w)

  # ivars of several kinds, which a script writes with
  # instance_variable_set, and which line reads
  class Cell
    def initialize(name, w)
      @name = name
      @label = "cell"
      @w = w
      @ratio = w / 2.0
      @kind = :square
      @open = false
      @owner = Counter.new(name)
      @tags = ["a", "b"]
      @sizes = { "w" => 1 }
    end

    # @late is set here first
    def grow
      @late = :late
    end

    def line = "#{@name} #{@label.upcase} #{@w + 1} #{@ratio * 2} #{@kind} #{@open ? 'open' : 'shut'} #{@owner.bump(1)}"
  end

  #: (String, Integer) -> Cell
  def self.cell(name, w) = Cell.new(name, w)
  def self.cell_grow(c) = c.grow
  def self.cell_line(c) = c.line

  # Hash keys of the program: a Struct, and an object with a hash and an
  # eql? of its own, each looked up by an equal one
  class Tag
    attr_reader :name

    def initialize(name)
      @name = name
    end

    def hash = @name.hash
    def eql?(other) = other.is_a?(Tag) && @name == other.name
  end

  #: () -> Integer
  def self.record_keys
    h = { "s" => 0, 1 => 0 }
    h[Pair.new([1], "a")] = 10
    h[Tag.new("t")] = 5
    (h[Pair.new([1], "a")] || 100) + (h[Tag.new("t")] || 1000)
  end

  #: () -> Tag
  def self.record_tag = Tag.new("t")

  # a class whose copies have a list of their own
  class Basket
    attr_reader :items, :copied

    def initialize(items)
      @items = items
      @copied = false
    end

    def initialize_copy(orig)
      @items = orig.items.dup
      @copied = true
    end

    def add(v)
      @items << v
      self
    end
  end

  #: () -> Basket
  def self.basket = Basket.new([1, 2])

  # records: a Data and a Struct, whose members a script reads, and writes
  # on the Struct, by name through the table of --ext-class
  Point = Data.define(:x, :y)
  Pair = Struct.new(:left, :right)

  #: () -> Point
  def self.record_point = Point.new(x: [1, 2], y: "s")

  #: () -> Pair
  def self.record_pair = Pair.new([3, 4], "t")

  # a class under a Struct, whose reader the program defines again, a Data
  # with an initialize of its own, and a Data of Integers
  class Box < Struct.new(:w, :label)
    def label = "<#{super}>"
  end
  Price = Data.define(:amount, :unit) do
    def initialize(amount:, unit: "yen") = super
  end
  Dot = Data.define(:x, :y)

  # a Struct that holds itself
  Ring = Struct.new(:v, :nxt)

  #: (untyped) -> Ring
  def self.record_ring(v)
    r = Ring.new(v, nil)
    r.nxt = r
    r
  end

  #: () -> Box
  def self.record_box = Box.new(3, "b")

  #: () -> Price
  def self.record_price = Price.new(amount: 5)

  #: () -> Dot
  def self.record_dot = Dot.new(1, 2)

  #: (Shape) -> Integer
  def self.grow(s) = s.grow

  # A String parameter: the wrapper of the entry takes both forms of a
  # String, and no other value
  #: (String) -> Integer
  def self.len(s) = s.bytesize

  # A Hash whose values are of any kind: a script passes a Hash of its own,
  # and the entry gets a copy of the kind of the parameter
  #: (Hash[Symbol, untyped]) -> String
  def self.describe(attrs)
    attrs.keys.map(&:to_s).sort.join(",") + " " + attrs[:name].to_s
  end

  # Hashes with one kind of key and one kind of value: a script stores a
  # pair of that kind, and the kernel reads it
  class Tables
    attr_reader :names, :counts, :squares, :labels

    def initialize
      @names = { "a" => "x" }
      @counts = { "a" => 1 }
      @squares = { 2 => 4 }
      @labels = { 1 => "one" }
    end

    def show
      "#{@names["b"]} #{@counts["b"] + 1} #{@squares[3] + 1} #{@labels[2]} " \
        "#{@names.size} #{@counts.size} #{@squares.size} #{@labels.size}"
    end
  end

  #: () -> Tables
  def self.tables = Tables.new

  def self.ping(x) = x
  def self.add(a, b) = a + b
  def self.make(name) = Counter.new(name)
  def self.bump(c, k) = c.bump(k)
  def self.boom(msg) = raise(ArgumentError, msg)
  def self.pair(a) = [a, a]

  # AOT code that calls Fluxpinel: each file names a plugin, which answers its
  # greeting through a method of Fluxpinel
  def self.greet_all(paths, who)
    out = []
    paths.each do |path|
      plugin = Fluxpinel.load(path)
      out << Fluxpinel.call(plugin, "greet", [who])
    end
    out
  end

  def self.script(src) = Fluxpinel.eval(src)

  # a String as code at a place of the kernel, with the lexical scopes of
  # the place and one local of it
  def self.scoped(scope, src, n) = Fluxpinel.eval_with(self, scope, src, ["n"], [n], "scoped", 1)

  # the same, and the code has the block of the call for its yield
  def self.yielded(src, &b) = Fluxpinel.eval_with_block(self, "Object", src, nil, nil, "yielded", 1, b)

  # A run of Fluxpinel for the kernel that a jump can end (a `return` of a
  # Proc of a script): the line after the call tells that the kernel went
  # on, and the ensure tells that its frame ended.
  def self.jump_eval_with(pr)
    r = Fluxpinel.eval_with(self, "Object", "pr.call", ["pr"], [pr], "jump", 1)
    puts "after eval_with: #{r.inspect}"
  ensure
    puts "ensure eval_with"
  end

  def self.jump_call(pr)
    r = Fluxpinel.call(pr, "call", nil)
    puts "after call: #{r.inspect}"
  ensure
    puts "ensure call"
  end

  def self.jump_eval(src)
    r = Fluxpinel.eval(src)
    puts "after eval: #{r.inspect}"
  ensure
    puts "ensure eval"
  end

  # the same with the block of the call, which the kernel hands on
  def self.jump_block(&b)
    r = Fluxpinel.call(b, "call", [1])
    puts "after block: #{r.inspect}"
  ensure
    puts "ensure block"
  end

  def self.jump_each(&b) = Fluxpinel.eval_with(self, "Object", "[1, 2].each(&b)", ["b"], [b], "jump", 1)

  # an ensure that ends the jump with a return of its own
  def self.jump_ensure_return(pr)
    Fluxpinel.call(pr, "call", nil)
  ensure
    return 9
  end

  # an ensure that runs a script, which has a jump of its own
  def self.jump_ensure_script(pr, obj)
    Fluxpinel.call(pr, "call", nil)
  ensure
    puts "ensure script: #{Fluxpinel.call(obj, "inner", nil).inspect}"
  end

  def self.yield_one(&b) = b.call(1)

  def self.halt(v) = throw(:halt, v)

  # AOT code that drives a console session, as a socket server would
  #: (Array[String]) -> String
  def self.console(lines)
    session = Fluxpinel.session
    out = "fx> "
    lines.each do |line|
      reply = Fluxpinel.feed(session, line)
      # nil: an exit closed the session
      break unless reply
      out += reply
    end
    out
  end

  def self.rescue_script(src)
    Fluxpinel.eval(src)
  rescue ArgumentError => e
    "rescued in AOT: #{e.message}"
  end

  # n threads of the kernel, each with a console session of its own, run
  # the same lines at the same time, as the sessions of a server do. The
  # answers come back in the order of the threads.
  #: (Integer, Array[String]) -> Array[String]
  def self.sessions(n, lines)
    threads = []
    i = 0
    while i < n
      threads << Thread.new(i) { |k| console(lines.map { |l| l.sub("K", k.to_s) }) }
      i += 1
    end
    threads.map(&:value)
  end
end

# A thread at the top level: the init of the kernel starts the scheduler,
# as a server does, before Fluxpinel starts (src/fiber.c, fx_sched_start)
FxKernel::STARTED = Thread.new { :started }.value

# CRuby's Ruby module, which the kernel opens again (test/host/ruby_reopen.rb)
module Ruby
  def self.kernel_probe(n) = "kernel #{n}"
end

# builtin modules that compiled code opens again (test/host/builtin_module_reopen.rb):
# a call of Process.pid does it to Process, with spinel's own Ruby for it
module FxKernel
  def self.pids = [Process.pid, Process.ppid]
end

module GC
  def self.kernel_mark = :gc
end

module FileTest
  def self.kernel_mark = :file_test
  def self.kernel_sum(a, b = 10) = a + b
end

# subclasses of builtin classes (test/host/builtin_subclass.rb)
module FxKernel
  class Word < String
    attr_reader :parts
    def initialize(name, parts)
      super("#{name}(#{parts.join(' ')})")
      @parts = parts
    end

    def count_with(n = 1) = parts.size + n
    def each_part = parts.each { |x| yield x }
    def to_s = "word #{super}"
  end

  class Rows < Array
    attr_accessor :title
    def total = sum { |x| x }
  end

  class Opts < Hash
    def flag?(k) = self[k] == true
  end

  def self.word = Word.new("a", %w[one two])
  def self.word?(x) = x.is_a?(Word) ? x.parts.size : -1

  def self.rows
    r = Rows.new
    r << 1 << 2
    r.title = "t"
    r
  end

  def self.opts
    o = Opts.new
    o[:v] = true
    o
  end
end

# Marshal in the kernel (test/host/marshal_beside_kernel.rb).
module FxKernel
  class Crate
    attr_reader :item

    def initialize(item) = @item = item
  end

  def self.dumped(value) = Marshal.dump(value)

  def self.loaded(data) = Marshal.load(data)
end

# Classes of the kernel with no name (test/host/nameless_kernel_class.rb).
module FxKernel
  NAMELESS = [Class.new, Module.new, Struct.new(:a)]

  def self.nameless(i) = NAMELESS[i]

  # a name given at run time, a class made at run time, singleton classes
  Given = [Class.new][0]
  def self.given = Given
  def self.fresh = Class.new { def hi = 1 }
  def self.tag_singleton = Tag.singleton_class
  def self.string_singleton = String.singleton_class
  def self.shown(value) = "#{value.inspect} #{value}"
end

# Methods that a script defines again (test/host/redefine_compiled.rb).
module FxKernel
  module Dated
    def date = "today"
  end

  class Paper
    def title = "paper"
    def self.size = 4
  end

  class Report < Paper
    include Dated
    attr_reader :pages

    def initialize(pages) = @pages = pages
    def head = [title, date, pages, body, foot]
    protected def foot = "foot"
    private def body = "body"
  end

  def self.head(report) = report.head
end

# Calls on any value that a script hands over (test/host/script_subclass_calls.rb).
module FxKernel
  CALLS = {
    upcase: ->(x) { x.upcase },
    size: ->(x) { x.size },
    size_safe: ->(x) { x&.size },
    size_sent: ->(x) { x.public_send(:size) },
    size_of_each: ->(x) { [x].map(&:size) },
    fetch: ->(x) { x[0] },
    store: ->(x) { x[0] = "z" },
    store_or: ->(x) { x[0] ||= 1 },
    map: ->(x) { x.map { |v| v } },
    detect: ->(x) { x.detect { |v| v } },
    walk: ->(x) { x.each { |v| v }.class == x.class },
    indexed: ->(x) { x.each_with_index.to_a.size },
    sort_by: ->(x) { x.sort_by { |v| v.to_s }.size },
    each_slice: ->(x) { x.each_slice(1) { |v| v }.class == x.class },
    add: ->(x) { x + x },
    add_to: ->(x) { y = x; y += x; y },
    append: ->(x) { (x << "q").size },
    empty: ->(x) { x.empty? ? 1 : 2 },
    to_s: ->(x) { x.to_s },
    text: ->(x) { "#{x}" },
    inspect: ->(x) { x.inspect },
    equal: ->(x) { x == 1 },
    unequal: ->(x) { x != 1 },
    answers: ->(x) { [x.respond_to?(:size), x.respond_to?(:upcase)] },
    kind: ->(x) { [x.is_a?(String), x.is_a?(Array), x.is_a?(Hash)] },
    year: ->(x) { x.year },
    nil: ->(x) { x.nil? },
    told: ->(x) { case x when String, Array, Hash then x.size else 0 end },
  }

  def self.call_of(name, value) = CALLS.fetch(name).call(value)
  def self.calls = CALLS.keys
end

# Methods whose parameter is an Array of Integers or a Hash with Symbol keys:
# spinel passes a copy to them
class FxCopies
  class Box
    attr_reader :list
    def initialize(l) = @list = l
  end
  Pair = Struct.new(:l, :r)
  class Oops < StandardError
    attr_reader :what
    def initialize(w) = (@what = w; super("oops"))
  end
  # the copy can leave the method
  def self.o_list(a) = [a, 1]
  def self.o_hash(a) = { a: a }
  def self.o_ivar(a) = (@kept = a; a.first)
  def self.o_ivar_get = @kept
  def self.o_cvar(a) = (@@kept = a; a.first)
  def self.o_cvar_get = @@kept
  def self.o_glob(a) = ($fx_kept = a; a.first)
  def self.o_yield(a) = yield(a)
  def self.o_proc(a) = proc { a.first }
  def self.o_lam(a) = -> { a }
  def self.o_struct(a) = Pair.new(a, 1)
  def self.o_obj(a) = Box.new(a)
  def self.o_raise(a) = raise(Oops.new(a))
  def self.o_thread(a) = Thread.new(a) { |x| x }.value
  def self.o_thread2(a) = Thread.new { a.first }.value
  def self.o_fiber(a) = Fiber.new { a }.resume
  def self.o_push(a) = (l = [[0]]; l << a; l)
  def self.o_dup(a) = a.dup
  def self.o_enum(a) = a.each
  def self.o_blk(a) = [1].map { a }
  def self.o_via(a) = o_list(a)
  def self.o_via2(a) = (b = a; o_via(b))
  def self.o_opt(a = [1]) = [a]
  def self.o_kw(a: [1]) = [a]
  def self.o_rest(*l) = l[0]
  def self.i_rest(x, *r) = x + r.size
  # it stays in the method
  def self.i_size(a) = a.length
  def self.i_each(a) = (t = 0; a.each { |v| t += v }; t)
  def self.i_map(a) = a.map { |v| v + 1 }
  def self.i_local(a) = (b = a; b.first)
  def self.i_via(a) = i_size(a) + i_each(a)
  def self.i_plus(a) = a + [3]
  def self.i_rplus(a) = [3] + a
  def self.i_eq(a) = a == [1, 2]
  def self.i_req(a) = [1, 2] == a
  def self.i_str(a) = "#{a}!"
  def self.i_cond(a) = a.empty? ? 0 : a.first
  def self.i_if(a) = (if a then 1 else 2 end)
  def self.i_blk(a) = [1, 2].map { |x| a.first + x }
  def self.i_blk2(a) = (r = 0; [1, 2].each { |x| r += a.first; a }; r)
  def self.i_splat(a) = [*a, 9]
  def self.i_while(a) = (i = 0; (i += a[i]) while i < 1; i)
  def self.i_ewi(a) = a.each_with_index.map { |v, i| v * i }
  def self.i_slice(a) = a.each_slice(1).to_a
  def self.i_to_a(a) = [a.to_a, 1]
  def self.i_for(a) = (t = 0; for v in a do t += v end; t)
  def self.i_opt(a = [1]) = a.length
  def self.i_kw(a: [1]) = a.length
  # it is the answer
  def self.r_same(a) = a
  def self.r_or(a, f) = f ? a : [0]
  def self.r_push(a) = a << 3
  def self.r_changed(a) = (a << 3; a)
  def self.r_ret(a) = (return a if a.first == 1; [0])
  def self.r_nil(a, f) = (a << 4; f ? a : nil)
  def self.r_other(a) = (a << 5; [8])
  def self.r_via(a) = r_push(a)
  def self.r_via2(a) = (x = r_same(a); x.first)
  def self.r_two(a, b) = (a << 6; b << 7; a)
  def self.r_rescue(a) = (begin; a << 5; raise "boom"; rescue RuntimeError; a; end)
  def self.r_yield(a) = (yield; a << 1; a)
  def self.r_to_a(a) = a.to_a
  def self.r_bang(a) = a.map! { |v| v + 1 }
  def self.r_uniq(a) = a.uniq!
  def self.r_opt(a = [1]) = a
  def self.r_kw(a: [1]) = a
  def self.h_same(h) = h
  def self.h_put(h) = (h[:b] = 2; h)
  def self.h_list(h) = [h]
  def self.h_len(h) = h.length
  def self.h_to_h(h) = h.to_h
  # the parameter is the object, not a copy
  def self.m_list(a) = [a]
  # the calls that give the parameters their kinds
  def self.warm
    a = [1, 2]
    [o_list(a), o_hash(a), o_ivar(a), o_ivar_get, o_cvar(a), o_cvar_get, o_glob(a), o_yield(a) { |x| x }, o_proc(a), o_lam(a),
     o_struct(a), o_obj(a).list, o_thread(a), o_thread2(a), o_fiber(a), o_push(a), o_dup(a), o_enum(a), o_blk(a), o_via(a), o_via2(a), o_opt(a), o_kw(a: a)].size
    [o_rest(a), i_rest(1, 2)].size
    [i_size(a), i_each(a), i_map(a), i_local(a), i_via(a), i_plus(a), i_rplus(a), i_eq(a), i_req(a), i_str(a), i_cond(a), i_if(a), i_blk(a),
     i_blk2(a), i_splat(a), i_while(a), i_ewi(a), i_slice(a), i_to_a(a), i_for(a), i_opt(a), i_kw(a: a)].size
    [r_same(a), r_or(a, true), r_push([1]), r_changed([1]), r_ret(a), r_nil([1], true), r_other([1]), r_via([1]), r_via2(a), r_two([1], [2]),
     r_rescue([1]), r_yield([1]) { 1 }, r_to_a(a), r_bang([1]), r_uniq([1]), r_opt(a), r_kw(a: a)].size
    [h_same({ a: 1 }), h_put({ a: 1 }), h_list({ a: 1 }), h_len({ a: 1 }), h_to_h({ a: 1 }), m_list([1, "a"])].size
    o_raise(a) if a.empty?
  end
end

# Methods whose parameter is a String, with one call of #size on it
class FxTexts
  def self.same(s) = s
  def self.given(s) = yield(s)
  def self.direct(s) = s.size
  def self.passed(s) = direct(s)
  def self.chosen(s) = (s.empty? ? "zz" : s).size
  def self.either(s) = (s || "zz").size
  def self.held(s) = (t = s.empty? ? "zz" : s; t.size)
  def self.rescued(s) = (begin; s; rescue; "q"; end).size
  def self.field(s) = FxCopies::Box.new(s).list.size
  def self.element(s) = [s, "b"].first.size
  def self.member(s) = { "k" => s }["k"].size
  def self.yielded(s) = given(s) { |v| v.size }
  def self.answered(s) = same(s).size
  def self.changed(s) = (s << "x").size
  def self.largest(s) = [s, "a"].max.size
  def self.threaded(s) = Thread.new { s.size }.value
  # a String of no class of the script
  def self.text(s) = s.to_s.size
  def self.joined(s) = (s + "x").size
  def self.interpolated(s) = "#{s}".size
  def self.replaced(s) = "a".dup.replace(s).size
  # no #size
  def self.upper(s) = s.upcase
  def self.kept(s) = [s]
  def self.warm
    s = +"ab"
    [same(s), direct(s), passed(s), chosen(s), either(s), held(s), rescued(s), field(s), element(s), member(s), yielded(s),
     answered(s), changed(s), largest(s), threaded(s), text(s), joined(s), interpolated(s), replaced(s), upper(s), kept(s)].size
  end
end

module FxKernel
  class NumberedRows < Array
    def size = 42
    def [](index) = index + 100
  end

  class NamedOpts < Hash
    def [](key) = key.to_s
  end

  def self.numbered_rows = NumberedRows.new
  def self.named_opts = NamedOpts.new
end

module FxTag; end
# Methods that ask an argument for its class, and what its class has
class FxAsks
  def self.arr(a) = [a.is_a?(Array), a.is_a?(Enumerable), a.kind_of?(Hash), Array === a]
  def self.responds(a) = [a.respond_to?(:size), a.respond_to?(:nothing)]
  def self.responds_top(a) = a.respond_to?(:top)
  def self.comparable(a) = a.is_a?(Comparable)
  def self.chosen(a)
    case a
    when Hash then 1
    when Array then 2
    end
  end
  def self.chosen_by(a)
    case a
    when Comparable then 1
    else 2
    end
  end
  def self.kind(a, k) = a.is_a?(k)
  def self.kind_when(a, k)
    case a
    when k then 1
    else 2
    end
  end
  def self.kind_later(a, k)
    k = [k, 1].first
    a.is_a?(k)
  end
  def self.exact(a) = [a.instance_of?(Array), a.class == String, a.class != Hash]
  def self.not_hash(a) = [a.class == String, a.class != Hash, a.instance_of?(Hash), a.instance_of?(FxAsks), a.class == FxAsks]
  def self.sent(a) = [a.send(:size), a.public_send(:first), a.__send__(:include?, 1)]
  def self.sent_to(a) = a.send(:push, 3)
  def self.responds_any(a, m) = a.respond_to?(m)
  def self.exc_readers(a) = [a.respond_to?(:name), a.respond_to?(:key), a.respond_to?(:status), a.respond_to?(:message)]
  def self.raised(x)
    raise x
  rescue Exception => e
    [e.class.to_s, e.message]
  end
  def self.fields(a) = a.instance_variables
  def self.field?(a) = a.instance_variable_defined?(:@v)
  def self.named(a) = a.class.to_s
  def self.via(a) = named(a)
  def self.copied(a) = a.dup.class.to_s
  def self.field(a) = a.instance_variable_get(:@v)
  def self.total(a) = a.sum
  def self.text(s) = [s.class.to_s, s.dup.class.to_s, s.clone.class.to_s, s.is_a?(String), s.instance_of?(String), s.instance_variable_get(:@v)]
  def self.text_dup(s) = s.dup
  def self.title(s) = s
  def self.title_class(s) = title(s).class.to_s
  def self.title_class_held(s)
    t = title(s)
    t.class.to_s
  end
  def self.mixed(a) = [a.class.to_s, a.dup.class.to_s, a.clone.class.to_s, a.is_a?(Array), a.instance_of?(Array), a.instance_variables]
  def self.mixed_dup(a) = a.dup
  def self.any(x) = [x.class.to_s, x.class.name, x.dup.class.to_s, x.clone.frozen?, x.instance_variable_get(:@v), x.instance_variables, x.instance_variable_defined?(:@v)]
  def self.tags(a) = a.is_a?(FxTag)
  def self.text_tags(s) = [s.is_a?(FxTag), FxTag === s, s.instance_of?(String), s.is_a?(Enumerable), (s.is_a?(FxTag) ? 1 : 2), text_tag(s)]
  def self.text_tag(s)
    case s
    when FxTag then 1
    when String then 2
    end
  end
  def self.mixed_tags(a) = [a.is_a?(FxTag), FxTag === a, a.instance_of?(Array), a.is_a?(Comparable), (a.is_a?(FxTag) ? 1 : 2), mixed_tag(a)]
  def self.mixed_tag(a)
    case a
    when FxTag then 1
    when Array then 2
    end
  end
  def self.isa(x, k) = [x.is_a?(k), x.instance_of?(k), k === x, x.class == k]
  def self.any_dup(x) = x.dup
  def self.set(x, v) = x.instance_variable_set(:@w, v)
  def self.warm
    a = [1, 2]
    [arr(a), responds(a), responds_top(a), comparable(a), chosen(a), chosen_by(a), kind(a, Array), kind(a, 1), kind_when(a, Array), kind_when(a, 1), kind_later(a, Array), sent(a), sent_to(a), exact(a), not_hash(a), responds_any(a, :size), responds_any(a, "size"), fields(a), field?(a), title_class(+"a"), title_class_held(+"a"), named(a), via(a), copied(a), field(a), total(a), text(+"a"),
     text_dup(+"a"), tags(a), text_tags(+"a"), mixed_tags([1, "a", nil]), isa(1, [String, 1][0]), mixed([1, "a", nil]), mixed_dup([1, "a", nil]), set(Object.new, 1)].size +
      [1, "a", :b, [1], { a: 1 }, Time.at(0), Object.new].sum { |x| any(x).size + isa(x, String).size + isa(x, Array).size + [any_dup(x)].size }
  end
end

# `dup` of a value that an instance variable holds under its own type
class FxKept
  def initialize(list, pairs, text) = (@list = list; @pairs = pairs; @text = text)
  def list = @list.dup
  def pairs = @pairs.dup
  def text = @text.dup
end
FxKept.new([1, "a", nil], { "a" => 1, :b => "x" }, String.new("a") << "b").then { |k| [k.list, k.pairs, k.text].size }

# Methods that ask a boxed argument for its class where a test has told it
class FxHeld
  def initialize(v) = @v = v
end
class FxHeldError < StandardError; end
class FxNarrowed
  def self.held(x)
    if x.is_a?(FxHeld)
      [x.instance_variable_get(:@v), x.class.to_s, x.is_a?(FxHeld), x.is_a?(Comparable), x.instance_of?(FxHeld), x.instance_variables, x.respond_to?(:top)]
    else
      []
    end
  end
  def self.told(x)
    case x
    when FxHeldError then [x.is_a?(FxHeldError), x.is_a?(Class), x.class.to_s, x.instance_variable_defined?(:@v)]
    when FxHeld then [x.is_a?(Class), x.instance_variable_get(:@v), x.dup.class.to_s]
    when Array then [x.is_a?(Enumerable), x.class.to_s, x.instance_variable_get(:@v), x.size]
    when Hash then [x.is_a?(Enumerable), x.class.to_s, x.instance_variable_get(:@v), x.size]
    when String then [x.is_a?(Comparable), x.class.to_s, x.instance_variable_get(:@v), x.size]
    when Integer then [x.is_a?(Comparable), x.class.to_s]
    else []
    end
  end
  def self.warm = [FxHeld.new(1), FxHeldError.new("a"), [1], { a: 1 }, +"a", 1, nil].sum { |x| held(x).size + told(x).size }
end

# Methods that change a String or an Array in a slot that may hold either
class FxJoined
  def initialize
    @kept = { "list" => [1], "text" => +"x" }
  end
  attr_reader :kept
  def put(k, v) = @kept[k] = v
  def one(k, v) = @kept[k].concat(v)
  def chosen(k, v) = @kept[k].concat(v.is_a?(Array) || v.is_a?(String) ? v : [v])
  def pushed(k, v) = @kept[k] << v
  def ahead(k, v) = @kept[k].prepend(v)
  def replaced(k, v) = @kept[k].replace(v)
  def self.warm
    j = new
    j.put("more", [2]); j.put("name", +"y")
    [j.one("list", [2]), j.one("text", "y"), j.chosen("list", 3), j.pushed("list", 4), j.pushed("text", "c"),
     j.ahead("list", 0), j.ahead("text", "0"), j.replaced("more", ["m", 1]), j.replaced("name", "n")]
  end
end

# Methods that run a builtin method of an argument by no call of its name
class FxHidden
  def self.first_of(x)
    case x
    in [a, *] then a
    else nil
    end
  end
  def self.a_of(x)
    case x
    in { a: } then a
    else nil
    end
  end
  def self.dug(x) = [x].dig(0, 0)
  def self.folded(xs) = xs.inject(:+)
  def self.pairs(h) = [*h]
  def self.mapped(f) = [1, 2].map(&f)
  def self.each_of(a) = a.each { |x| x }
  def self.key(k, l) = { k => 1 }[l]
  def self.uniq(k, l) = [k, l].uniq.size
  def self.dup_size(s) = s.dup.size
  def self.clone_size(s) = s.clone.size
  def self.minus_size(s) = (-s).size
  def self.size_method(s) = s.method(:size).call
  def self.dup_list(a) = a.dup.concat([3])
  def self.text_key(s) = { "abc" => 1 }.key?(s)
  def self.text_uniq(s) = ["abc", s].uniq.size
  def self.text_minus(s) = ([s] - ["abc"]).size
  def self.text_max(s) = ["b", s].max.length
  def self.text_minmax(s) = ["b", s].minmax.size
  def self.warm
    m = [1, "a", nil]
    [first_of(m), first_of("a"), a_of({ a: 1 }), a_of(1), dug(m), dug({ 0 => "a", b: 1 }), folded([1, 2, 0.5]), folded([[1], ["a"], [nil]]), pairs({ a: 1, "b" => 2 }), pairs(1),
     mapped(:to_s), mapped(proc { 1 }), each_of(m), key([1], m), key("a", 1), uniq([1], m), uniq("a", 1), dup_size(+"a"), clone_size(+"a"), minus_size(+"a"),
     size_method(+"a"), dup_list(m), text_key(+"a"), text_uniq(+"a"), text_minus(+"a"), text_max(+"a"), text_minmax(+"a")].size
  end
end

# Keywords that `**h` gives, of the class of h in CRuby
class FxKeywords
  def self.size_of(**k) = k.size
  def self.read(**k) = k[:a]
  def self.class_of(**k) = k.class
  def self.named(a: 0, **k) = [a, k.class, k.size]
  def self.only(a: 0, b: 0) = a + b
  def self.last_of(*a) = a.last.size
  def self.pos(o) = o.size
  def self.passed(h) = size_of(**h)
  def self.passed_read(h) = read(**h)
  def self.passed_class(h) = class_of(**h)
  def self.passed_named(h) = named(**h)
  def self.passed_only(h) = only(**h)
  def self.passed_last(h) = last_of(**h)
  def self.passed_pos(h) = pos(**h)
  def self.passed_more(h) = size_of(c: 1, **h)
  def self.passed_sent(h) = send(:size_of, **h)
  def self.anon(**) = size_of(**)
  def self.passed_anon(h) = anon(**h)
  def self.yielded(h) = yield(**h)
  def self.passed_block(h) = yielded(h) { |**k| k.size }
  def self.written(h) = [{ **h }.class, { **h }.size]
  def self.taker = proc { |a = 0, **k| [a, k.class] }
  def self.named_taker = proc { |a: 0, **k| [a, k.class] }
  def self.warm
    [{ a: 1, "b" => 2 }, { a: 1 }].map { |h|
      [passed(h), passed_read(h), passed_class(h), passed_named(h), passed_only({ a: 1 }), passed_last(h), passed_pos(h),
       passed_more(h), passed_sent(h), passed_anon(h), passed_block(h), written(h)].size }
  end
end

# Methods whose calls in the kernel pass arguments of one kind each, for a
# script that passes others (test/host/argument_kinds.rb): a method with a
# super, a default, a keyword or a yield is called through a forwarder.
class FxKinds
  class ByName < Hash
    def [](key) = super(key.is_a?(Symbol) ? key.to_s : key)
    def []=(key, v)
      super(key.is_a?(Symbol) ? key.to_s : key, v)
    end
    def store(key, v) = super(key.is_a?(Symbol) ? key.to_s : key, v)
    def fetch(key, *d) = super(key.is_a?(Symbol) ? key.to_s : key, *d)
    def key?(key) = super(key.is_a?(Symbol) ? key.to_s : key)
  end

  # the same, with only String keys in the kernel
  class ByText < Hash
    def [](key) = super(key.is_a?(Symbol) ? key.to_s : key)
    def key?(key) = super(key.is_a?(Symbol) ? key.to_s : key)
  end

  # ...and a class, from a read of another Hash by the same name
  class ByClass < Hash
    @@seen = { self => {} }
    def [](key) = super(key.is_a?(Symbol) ? key.to_s : key)
    def seen = @@seen[self.class][String]
  end

  class Row < Array
    def [](i) = super(i.is_a?(String) ? i.size : i)
    def include?(x) = super(x.is_a?(Symbol) ? x.to_s : x)
  end

  class Text < String
    def [](x) = super(x.is_a?(Symbol) ? x.to_s : x)
  end

  def sym(x, o = 1) = [x, o]
  def cls(x, o = 1) = [x, o]
  def range(x, o = 1) = [x, o]
  def regexp(x, o = 1) = [x, o]
  def flag(x, o = 1) = [x, o]
  def plain_flag(x) = [x]
  def key(x:) = [x]
  def key_default(x: :a) = [x]
  def block(x) = yield([x])
  def self.sym(x, o = 1) = [x, o]

  def self.by_name = ByName.new.tap { |h| h[:id] = "7" }
  def self.by_text = ByText.new.tap { |h| h["id"] = "7" }
  def self.by_class = ByClass.new.tap { |h| h["id"] = "7" }
  def self.row = Row.new.push("id", "b")
  def self.text = Text.new("xid3")
  def self.warm
    n = by_name
    n.store(:id, "7")
    t = by_text
    k = new
    [n[:id], n.fetch(:id), n.key?(:id), t["id"], t.key?("id"), by_class.seen, row[0], row.include?("id"), text["id"],
     k.sym(:a), k.cls(String), k.range(1..2), k.regexp(/a/), k.flag(true), k.plain_flag(true), k.key(x: :a),
     k.key_default(x: :b), k.block(:a) { |v| v }, sym(:a)].size
  end
end

# The ivars that a script stores in (test/host/ivar_store.rb), each of one
# kind in the kernel: by a method of the script and by instance_variable_set.
class FxStore
  def initialize
    @sym = :a
    @counts = { "a" => 1 }
    @names = { 1 => "a" }
    @span = 1..2
    @letters = "a".."b"
    @time = Time.at(0).utc
    @re = /a/
    @cls = String
    @ratio = 1.5
    @text = "t"
    @list = [1, 2]
    @maybe = nil
    @maybe = 2.5 if @ratio > 1
    @owner = FxKernel::Counter.new("o")
    @count = 1
  end

  def half(x) = x / 2
  def bump = @count += 1
  def total = @counts.values.sum + @span.sum + @list.sum
  def owner_name = @owner&.name
  def late = @late
  def late? = defined?(@late2) ? true : false
  def state = [@sym, @counts, @names, @span, @letters, @time&.year, @re, @cls, @ratio, @text, @list, @maybe, @count]

  def self.warm
    s = new
    [s.half(1.5), s.bump, s.total, s.owner_name, s.late, s.late?, s.state].size
  end

  # a class whose objects the kernel keeps its own inspect for, and one below
  class Named
    def initialize = (@n = 1; @f = 0.5)
    def inspect = "named"
    def n = @n
    def f = @f
  end

  class Under < Named
    def initialize = (super; @m = :m)
    def m = @m
  end
end

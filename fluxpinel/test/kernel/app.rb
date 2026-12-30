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
    members: ->(x) { Set.new([x]).include?(x) && Set.new(x.to_a).class },
  }

  def self.call_of(name, value) = CALLS.fetch(name).call(value)
  def self.calls = CALLS.keys
end

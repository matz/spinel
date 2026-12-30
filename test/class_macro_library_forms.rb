# Class macros as libraries write them: each hands define_method a name it builds from its arguments

# a memoizer over instance_method
module A1
  module Memo
    def memoize(name)
      orig = instance_method(name)
      ivar = :"@__#{name.to_s.delete("?!")}"
      define_method(name) do
        return instance_variable_get(ivar) if instance_variable_defined?(ivar)
        instance_variable_set(ivar, orig.bind(self).call)
      end
    end
  end
  class K
    extend Memo
    def big = (puts "calc"; 42)
    memoize :big
  end
  k = K.new; p k.big, k.big
end

# a delegator with a prefix and keywords
module A2
  module Del
    def delegate(*methods, to:, prefix: nil, allow_nil: false)
      methods.each do |m|
        name = prefix ? "#{prefix == true ? to : prefix}_#{m}" : m
        define_method(name) do |*args, &blk|
          t = send(to)
          next nil if t.nil? && allow_nil
          t.public_send(m, *args, &blk)
        end
      end
    end
  end
  class P
    extend Del
    attr_reader :list, :none
    def initialize = @list = [3, 1, 2]
    delegate :size, :first, to: :list
    delegate :sort, to: :list, prefix: true
    delegate :foo, to: :none, allow_nil: true
  end
  x = P.new
  p x.size, x.first, x.list_sort, x.foo
end

# an enum over a list with its indexes
module A3
  module Enumish
    def enum(name, values)
      values.each_with_index do |v, i|
        const_set(v.to_s.upcase, i)
        define_method("#{v}?") { instance_variable_get("@#{name}") == i }
        define_method("#{v}!") { instance_variable_set("@#{name}", i); self }
      end
      define_method(name) { values[instance_variable_get("@#{name}")] }
    end
  end
  class Order
    extend Enumish
    enum :state, %i[open paid sent]
    def initialize = @state = 0
  end
  o = Order.new
  p o.open?, o.paid!.paid?, o.state, Order::SENT
end

# settings whose default is a value or a block
module A4
  class Settings
    class << self
      def setting(name, default: nil, &blk)
        defaults[name] = blk || default
        define_method(name) do
          @values.fetch(name) { d = self.class.defaults[name]; d.respond_to?(:call) ? d.call : d }
        end
        define_method(:"#{name}=") { |v| @values[name] = v }
      end
      def defaults = (@defaults ||= {})
    end
    def initialize = @values = {}
    setting :port, default: 80
    setting(:host) { "local" }
  end
  s = Settings.new
  p s.port, s.host
  s.port = 81
  p s.port
end

# hooks a module gives the class that includes it
module A5
  module Callbacks
    def self.included(base) = base.extend(ClassMethods)
    module ClassMethods
      %w[before after].each do |kind|
        define_method("#{kind}_save") do |*names, &blk|
          hooks[kind.to_sym].concat(names)
          hooks[kind.to_sym] << blk if blk
        end
      end
      def hooks = (@hooks ||= Hash.new { |h, k| h[k] = [] })
    end
    def run(kind) = self.class.hooks[kind].each { |h| h.is_a?(Proc) ? instance_exec(&h) : send(h) }
  end
  class Doc
    include Callbacks
    before_save :check, :stamp
    after_save { puts "after #{@n}" }
    def initialize = @n = 1
    def check = puts("check")
    def stamp = @n += 1
    def save = (run(:before); puts "saved"; run(:after))
  end
  Doc.new.save
end

# names and a Hash of aliases
module A8
  module Predicates
    def predicate(*names, **aliases)
      names.each { |n| define_method(:"#{n}?") { !!instance_variable_get(:"@#{n}") } }
      aliases.each { |n, src| define_method(:"#{n}?") { !!instance_variable_get(:"@#{src}") } }
    end
  end
  class F
    extend Predicates
    predicate :a, :b, c: :a
    def initialize = (@a = 1; @b = nil)
  end
  f = F.new
  p f.a?, f.b?, f.c?
end

# a table the class keeps
module A10
  class Cmd
    def self.option(name, short: name.to_s[0], desc: "")
      (@options ||= []) << [name, short, desc]
      attr_accessor name
    end
    def self.options = @options
    option :verbose, desc: "talk"
    option :out, short: "f"
  end
  p Cmd.options
  c = Cmd.new; c.out = 3; p c.out, c.verbose
end

# a state machine
module A11
  class Machine
    def self.state(name, to: [])
      transitions[name] = Array(to)
      define_method("#{name}?") { @state == name }
      Array(to).each { |t| define_method("to_#{t}") { @state = t; self } unless method_defined?("to_#{t}") }
    end
    def self.transitions = (@transitions ||= {})
    state :idle, to: :run
    state :run, to: %i[idle done]
    state :done
    def initialize = @state = :idle
  end
  m = Machine.new
  p m.idle?, m.to_run.run?, m.to_done.done?, Machine.transitions
end

# a wrapper over an aliased method
module A12
  module Wrap
    def traced(*names)
      names.each do |n|
        alias_method "#{n}_without_trace", n
        define_method(n) do |*a, **k, &b|
          puts "> #{n}"
          r = send("#{n}_without_trace", *a, **k, &b)
          puts "< #{n}"
          r
        end
      end
    end
  end
  class S
    extend Wrap
    def add(a, b: 1) = a + b
    def each2 = yield(1) + yield(2)
    traced :add, :each2
  end
  p S.new.add(1, b: 4), S.new.each2 { |x| x * 10 }
end

# a converter that is the block, or a lambda in its place
module A13
  class Base
    def self.inherited(k)
      super
      k.instance_variable_set(:@fields, (@fields || []).dup)
    end
    def self.field(name, &conv)
      @fields << name
      conv ||= ->(v) { v }
      define_method(name) { conv.call(@data[name]) }
    end
    def self.fields = @fields
    @fields = []
    def initialize(d) = @data = d
  end
  class A < Base
    field :a
    field(:b) { |v| v.to_i }
  end
  class B < A
    field :c
  end
  x = B.new({a: 1, b: "2", c: 3})
  p x.a, x.b, x.c, B.fields, A.fields
end

# Float arguments
module A14
  class Model
    T = { a: 1.5, b: -2.0e3 }
    def self.attribute(name, type = :string, default: nil, scale: 1)
      defaults[name] = default
      define_method(name) { default }
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", v) }
      define_method("#{name}_scaled") { |x| x * scale } if scale
      const_set("#{name.upcase}_D", default)
    end
    def self.defaults = (@defaults ||= {})
    attribute :score, :float, default: 1.5, scale: 0.5
    attribute :low, default: 1.0
    attribute :rate, default: 2.5
    attribute :zero
    def self.lim(k) = define_method("lim_#{k}") { T[k] }
    lim :a
    lim :b
  end
  m = Model.new
  p m.score, m.score_scaled(3), m.rate, m.zero, Model.defaults, m.lim_a, m.lim_b, m.low
  p Model::SCORE_D, Model.defaults[:score].class
end

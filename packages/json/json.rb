# Spinel bundled `json` -- a typed native binding (Path B).
#
# JSON is backed by C in lib/sp_json.c. Rather than the compiler hardcoding
# the dispatch, this package declares the binding: `native_lib` names the
# strict-require feature, and each `native_func` maps a Ruby method to a C
# symbol with spinel-typed args/return. The compiler reads these at analyze
# time and emits direct, typed C calls (JSON.generate(x) -> sp_json_val(<boxed
# x>)), no FFI boxing.
#
# native_func :name, [arg_specs], ret_spec, "c_symbol"
#   specs: any (sp_RbVal) | string | int | float | bool | nil
module JSON
  native_lib "json"
  native_obj "packages/json/sp_json.o"   # carried C, linked only when required
  native_obj_reflect                     # gates the generated #to_json bridge (sp_obj_to_json_fn)
  native_func :__generate, [:any], :string, "sp_json_val"
  native_func :__escape, [:string, :int], :string, "sp_json_escape"
  native_func :__float, [:float, :int], :string, "sp_json_float_text"
  native_func :__dump,   [:any, :int], :string, "sp_json_dump"
  native_func :__parse,  [:string, :int, :int], :any, "sp_json_parse_flags"
  native_func :__pretty_generate, [:any], :string, "sp_json_pretty"
  native_func :__user_json, [:any, :any, :int], :any, "sp_json_user_text"
  native_func :__user_to_s, [:any], :any, "sp_json_user_to_s"
  native_func :__user_call, [:any, :any, :int], :any, "sp_json_user_call"

  # JSON.dump(obj[, io][, limit]), as CRuby's: an Integer second argument is
  # the nesting limit (past it, ArgumentError "exceed depth limit"), an IO
  # one gets the text written and is the answer; there is no 100-level cap
  # but that limit, and NaN / Infinity are written out (dump's allow_nan).
  def self.dump(obj, io = nil, limit = nil, kwargs = nil)
    if kwargs.nil?
      if limit.nil?
        if io.is_a?(Hash)
          kwargs = io
          io = nil
        end
      elsif limit.is_a?(Hash)
        kwargs = limit
        limit = nil
      end
    end
    unless io.nil?
      if io.respond_to?(:to_io)
        io = io.to_io
      elsif limit.nil? && !io.respond_to?(:write)
        limit = io
        io = nil
      end
    end
    if kwargs || @dump_default_options
      # options given: the State walk, with dump's defaults under them
      opts = dump_default_options.dup
      opts[:max_nesting] = limit if limit
      kwargs.each { |k, v| opts[k] = v } if kwargs
      begin
        return State.generate(obj, opts, io)
      rescue ::JSON::NestingError
        raise ArgumentError, "exceed depth limit"
      end
    end
    begin
      text = __dump(obj, limit ? limit.to_int : 0)
    rescue ::JSON::NestingError
      raise ArgumentError, "exceed depth limit"
    end
    return text if io.nil?
    io.write(text)
    io
  end

  # ---- parsing -------------------------------------------------------
  # See DESIGN.md. The C parser takes the options it can act on by itself
  # as flags; whatever calls the program's code (on_load, object_class,
  # array_class, create_additions) is applied here, by walking the parsed
  # tree innermost-first, the order in which json's own parser calls on_load.

  # parse flags, as sp_json.c reads them (SP_JSON_PF_*)
  # The ruby/json release whose behavior this package follows (its parser's
  # messages and defaults are 2.18.0's; its Coder's block takes `is_key`,
  # 2.15.2's), for the libraries that read it to choose a code path.
  VERSION = "2.18.0"

  PARSE_DUPLICATES = 1 # :nodoc:
  PARSE_NAN = 2 # :nodoc:
  PARSE_TRAILING = 4 # :nodoc:
  PARSE_CONTROL = 8 # :nodoc:
  PARSE_SYMBOLIZE = 16 # :nodoc:
  PARSE_DECIMAL = 32 # :nodoc:
  DEFAULT_MAX_NESTING = 100 # :nodoc:

  def self.parse(source, opts = nil)
    return __parse(source, DEFAULT_MAX_NESTING, PARSE_DUPLICATES) if opts.nil? && source.is_a?(String)
    Parser.new(source, opts).parse
  end

  # JSON.parse with no options, or with only options the C parser takes as
  # flags: the compiler sends such a call here (desugar_json_parse_core).
  # The answer is the C core's tree and nothing else, so it is typed as
  # JSON's core values, where JSON.parse's own answer may be any class the
  # Loader makes (object_class, create_additions). Avoids Parser and Loader
  # so core JSON.parse calls do not pull in Loader#__addition / Object.const_get.
  def self.__parse_core(source, opts = nil) # :nodoc:
    return __parse(source, DEFAULT_MAX_NESTING, PARSE_DUPLICATES) if opts.nil? && source.is_a?(String)
    src = __string(source)
    return __parse(src, DEFAULT_MAX_NESTING, PARSE_DUPLICATES) if opts.nil?
    max_nesting = DEFAULT_MAX_NESTING
    flags = PARSE_DUPLICATES
    opts.each do |k, v|
      case k
      when :max_nesting
        max_nesting = __nesting(v)
      when :allow_duplicate_key
        flags = v ? (flags | PARSE_DUPLICATES) : (flags & ~PARSE_DUPLICATES)
      when :allow_nan
        flags |= PARSE_NAN if v
      when :allow_trailing_comma
        flags |= PARSE_TRAILING if v
      when :allow_control_characters
        flags |= PARSE_CONTROL if v
      when :symbolize_names
        flags |= PARSE_SYMBOLIZE if v
      end
    end
    __parse(src, max_nesting, flags)
  end

  # the source as StringValue reads it
  def self.__string(v) # :nodoc:
    return v if v.is_a?(String)
    return v.to_str if v.respond_to?(:to_str)
    what = v.nil? ? "nil" : v == true ? "true" : v == false ? "false" : v.class.to_s
    raise TypeError, "no implicit conversion of #{what} into String"
  end

  # max_nesting as json's parser reads it: false or nil turns the check
  # off, anything else converts as a C int does (rb_num2int).
  def self.__nesting(v) # :nodoc:
    return 0 unless v
    unless v.is_a?(Integer)
      unless v.respond_to?(:to_int)
        what = v == true ? "true" : v.class.to_s
        raise TypeError, "no implicit conversion of #{what} into Integer"
      end
      v = v.to_int
    end
    if v > 2147483647 || v < -2147483648
      raise RangeError, "integer #{v} too #{v < 0 ? "small" : "big"} to convert to 'int'"
    end
    v
  end

  def self.parse!(source, opts = nil)
    o = { max_nesting: false, allow_nan: true }
    opts.each { |k, v| o[k] = v } if opts
    Parser.new(source, o).parse
  end

  def self.load_file(path, opts = nil)
    parse(File.read(path), opts)
  end

  def self.load_file!(path, opts = nil)
    parse!(File.read(path), opts)
  end

  class Parser
    def self.parse(source, opts = nil)
      new(source, opts).parse
    end

    def initialize(source, opts = nil)
      @source = JSON.__string(source)
      @max_nesting = DEFAULT_MAX_NESTING
      @flags = PARSE_DUPLICATES
      @loader = nil
      @decimal = false
      @freeze = false
      __configure(opts) if opts
    end

    def source
      @source.dup
    end

    def parse
      __run(@source)
    end

    # one parse of source with this Parser's options: #parse, and Config#parse
    # with a source of its own
    def __run(source) # :nodoc:
      tree = JSON.__parse(JSON.__string(source), @max_nesting, @flags)
      loader = @loader
      return tree if loader.nil?
      if @decimal
        # [tree, floats]: each float is its text, also listed in floats
        return loader.__with_decimals(tree[1]) { loader.walk(tree[0]) }
      end
      loader.walk(tree)
    end

    private

    def __configure(opts)
      @max_nesting = JSON.__nesting(opts[:max_nesting]) if opts.key?(:max_nesting)
      __flag(PARSE_DUPLICATES, opts[:allow_duplicate_key]) if opts.key?(:allow_duplicate_key)
      __flag(PARSE_NAN, opts[:allow_nan])
      __flag(PARSE_TRAILING, opts[:allow_trailing_comma])
      __flag(PARSE_CONTROL, opts[:allow_control_characters])
      __flag(PARSE_SYMBOLIZE, opts[:symbolize_names])
      dc = opts[:decimal_class]
      dc = nil if dc == Float
      @decimal = dc ? true : false
      __flag(PARSE_DECIMAL, @decimal)
      object_class = opts[:object_class]
      object_class = nil if object_class == Hash
      array_class = opts[:array_class]
      array_class = nil if array_class == Array
      # json's ParserOptions: anything but false (nil too: JSON.load's
      # default, which json 2.18 only warns about) turns additions on
      additions = opts.key?(:create_additions) && opts[:create_additions] != false
      if additions && opts[:symbolize_names]
        raise ArgumentError, "options :symbolize_names and :create_additions cannot be  used in conjunction"
      end
      on_load = opts[:on_load]
      @freeze = opts[:freeze] ? true : false
      if object_class || array_class || additions || on_load || dc || @freeze
        @loader = Loader.new(object_class, array_class, additions, opts[:match_string], on_load)
        @loader.decimal_class = dc if dc
        @loader.freeze_values = true if @freeze
      end
    end

    def __flag(bit, on)
      @flags = on ? (@flags | bit) : (@flags & ~bit)
    end

    # json 2.10's parser configuration: the options read once, then any
    # number of sources parsed with them (JSON::Coder's, and ruby/json's
    # Parser.new(source, opts).parse is Config.new(opts).parse(source)).
    class Config
      def initialize(opts = nil)
        @parser = Parser.new("", opts)
      end

      def parse(source)
        @parser.__run(source)
      end
    end
  end

  # What json's ParserOptions.prepare folds into one on_load proc, as an
  # object: spinel types a class with fixed fields better than a chain of
  # closures, and the order of the steps is the gem's.
  class Loader # :nodoc:
    def initialize(object_class, array_class, additions, match_string, on_load)
      @object_class = object_class
      @array_class = array_class
      @additions = additions
      @match_string = match_string
      @on_load = on_load
    end

    def walk(v)
      if v.is_a?(Hash)
        if @on_load || @freeze_values
          # json's parser passes each key through on_load too, ahead of
          # its value, and builds the object from what comes back; with
          # freeze: true a String key is the interned copy (-key)
          h = {}
          v.each do |k, x|
            nk = @freeze_values && k.is_a?(String) ? -k : k
            nk = __call_on_load(nk)
            h[nk] = walk(x)
          end
          v = h
        else
          v.each { |k, x| v[k] = walk(x) }
        end
      elsif v.is_a?(Array)
        i = 0
        while i < v.size
          v[i] = walk(v[i])
          i += 1
        end
      end
      call(v)
    end

    attr_writer :decimal_class, :freeze_values

    # the floats' texts the C parser listed, as a set by identity (their
    # object ids, alive for the walk in the parsed tree): a JSON string that
    # reads like a number is another object and stays a String. The set is
    # this parse's for the block, and the one before it comes back after: an
    # on_load that parses again with the same Config does not take it.
    def __with_decimals(list) # :nodoc:
      set = {}
      list.each { |d| set[d.object_id] = true }
      saved = @decimals
      @decimals = set
      begin
        yield
      ensure
        @decimals = saved
      end
    end

    # json's ParserOptions.prepare order: the additions step sees the
    # parsed Hash itself (and only when it is an object_class, so a
    # non-Hash object_class turns additions off), then array_class, then
    # object_class, then the program's on_load
    def call(v)
      v = __decimal(v) if @decimal_class && v.is_a?(String)
      # freeze: true, as json's parser builds each value: Hashes and Arrays
      # frozen, Strings interned, ahead of the steps below (on_load sees
      # the frozen value; array_class and object_class build their own)
      if @freeze_values
        if v.is_a?(String)
          v = -v
        elsif v.is_a?(Hash) || v.is_a?(Array)
          v.freeze
        end
      end
      v = __addition(v) if @additions
      ac = @array_class
      if ac && v.is_a?(Array)
        a = ac.new
        v.each { |x| a << x }
        v = a
      end
      oc = @object_class
      if oc && v.is_a?(Hash)
        v = __object(oc, v)
      end
      __call_on_load(v)
    end

    private

    # decimal_class: a float's text (one of @decimals, by identity) as json's
    # parser converts it: try_convert, else new, else the Kernel method of
    # the class's name (BigDecimal(text))
    def __decimal(v)
      ds = @decimals
      return v unless ds && ds.key?(v.object_id)
      dc = @decimal_class
      return dc.try_convert(v) if dc.respond_to?(:try_convert)
      # BigDecimal has no new: Kernel#BigDecimal, as json resolves it by name
      return BigDecimal(v) if defined?(BigDecimal) && dc == BigDecimal
      # (respond_to?(:new) on a class held in a variable answers false in
      # spinel, so new is the remaining case rather than a test)
      dc.new(v)
    end

    def __call_on_load(v)
      cb = @on_load
      cb ? cb.call(v) : v
    end

    def __object(oc, h)
      # spinel's OpenStruct is built in, and `klass.new` on a class held in
      # a variable does not reach it; OpenStruct.new(h) is the same object
      # json's `o = object_class.new; o[k] = v` builds.
      return OpenStruct.new(h) if defined?(OpenStruct) && oc == OpenStruct
      o = oc.new
      h.each { |k, x| o[k] = x }
      o
    end

    def __addition(v)
      if v.is_a?(String)
        ms = @match_string
        if ms
          ms.each do |pattern, klass|
            return klass.json_create(v) if pattern.match(v)
          end
        end
        return v
      end
      return v unless v.is_a?(@object_class || Hash)
      path = v[JSON.create_id]
      return v unless path
      ex = __core_exception(path, v)
      return ex if ex
      klass = begin
        Object.const_get(path)
      rescue NameError => e
        raise ArgumentError, "can't get const #{path}: #{e}"
      end
      creatable = klass.respond_to?(:json_creatable?) ? klass.json_creatable? : klass.respond_to?(:json_create)
      return v unless creatable
      klass.json_create(v)
    end

    # json/add/exception for a core exception class: spinel's core classes
    # are not in Object.const_get's table, so the names json/add/exception
    # would find are looked up here (Exception.json_create's own steps).
    def __core_exception(path, v)
      return nil unless Exception.respond_to?(:json_create)
      e = case path
          when "Exception" then Exception.new(v["m"])
          when "StandardError" then StandardError.new(v["m"])
          when "RuntimeError" then RuntimeError.new(v["m"])
          when "ArgumentError" then ArgumentError.new(v["m"])
          when "TypeError" then TypeError.new(v["m"])
          when "NameError" then NameError.new(v["m"])
          when "NoMethodError" then NoMethodError.new(v["m"])
          when "KeyError" then KeyError.new(v["m"])
          when "IndexError" then IndexError.new(v["m"])
          when "RangeError" then RangeError.new(v["m"])
          when "ZeroDivisionError" then ZeroDivisionError.new(v["m"])
          when "IOError" then IOError.new(v["m"])
          when "NotImplementedError" then NotImplementedError.new(v["m"])
          end
      return nil unless e
      e.set_backtrace(v["b"]) if v["b"]
      e
    end
  end

  # The classes json's API names: JSON::Ext's in CRuby, the package's own
  # here.
  def self.parser = Parser
  def self.state = State
  def self.generator = Ext::Generator

  module Ext # :nodoc:
    module Generator
    end
  end

  # A piece of JSON text written into the document as it is (json 2.10):
  #   JSON.generate({ count: 3, items: JSON::Fragment.new("[1, 2, 3]") })
  # The text is not checked.
  Fragment = Struct.new(:json) do
    def initialize(json)
      string = String.try_convert(json)
      # (ruby/json spelled this message with a leading blank through 3.0.1 and
      # dropped it in 3.1.0; the package follows the fixed spelling, the one a
      # current ruby raises)
      raise TypeError, "no implicit conversion of #{json.class} into String" unless string
      super(string)
    end

    # (json's is `to_json(state = nil, *)`; one rest parameter answering a
    # String is the shape the option-free C walk calls, and to_s keeps the
    # answer a String where a field read is untyped)
    def to_json(*)
      json.to_s
    end
  end

  NaN = Float::NAN
  Infinity = Float::INFINITY
  MinusInfinity = -Infinity

  # The key create_additions reads a class under, a thread's own as in json.
  def self.create_id
    Thread.current[:"JSON.create_id"] || "json_class"
  end

  def self.create_id=(name)
    Thread.current[:"JSON.create_id"] = name.dup.freeze
  end

  # ---- generating ----------------------------------------------------
  # See DESIGN.md. With no options the C walk does the whole document; a
  # State (or options, which make one) walks it here, calling #to_json(state)
  # on the program's objects as json's generator does, with C writing the
  # Strings and Floats.

  def self.generate(obj, opts = nil)
    return __generate(obj) if opts.nil?
    return __text(State.new(opts).generate(obj)) if opts.is_a?(State)
    __text(State.generate(obj, opts, nil))
  end

  # A State's generate answers the io it was given, or the String; with no io
  # only the String. One the program defines may answer something else.
  def self.__text(s) # :nodoc:
    raise NotImplementedError, "a JSON::State generate that answers no String is not supported in Spinel's json" unless s.is_a?(String)
    Kernel.String(s)   # (the same String, typed as one: it asks no to_s, which the program may define)
  end

  def self.fast_generate(obj, opts = nil)
    generate(obj, opts)
  end

  PRETTY_OPTIONS = { indent: "  ", space: " ", object_nl: "\n", array_nl: "\n" }.freeze # :nodoc:

  # Always the State walk: it lays out a program's own #to_json the way
  # json does, where the C pretty printer re-reads it (and misses some).
  def self.pretty_generate(obj, opts = nil)
    return __text(State.new(opts).generate(obj)) if opts.is_a?(State)
    options = PRETTY_OPTIONS
    if opts
      unless opts.is_a?(Hash)
        if opts.respond_to?(:to_hash)
          opts = opts.to_hash
        elsif opts.respond_to?(:to_h)
          opts = opts.to_h
        else
          raise TypeError, "can't convert #{opts.class} into Hash"
        end
      end
      options = options.merge(opts)
    end
    __text(State.generate(obj, options, nil))
  end

  # `x.to_json(state)` anywhere outside this file comes here (the compiler's
  # desugar_json_state_to_json): a core value's #to_json(state) is the State's
  # walk from the State's depth, as json's Hash#to_json(state) is.
  def self.__to_json(obj, state = nil)
    # a program object's own #to_json takes the argument as it was given
    unless obj.instance_of?(Hash) || obj.instance_of?(Array) || obj.instance_of?(String) || obj.is_a?(Integer) ||
           obj.is_a?(Float) || obj.nil? || true.equal?(obj) || false.equal?(obj) || obj.is_a?(Symbol) || obj.is_a?(Regexp)
      return obj.to_json(state).to_s if obj.respond_to?(:to_json)
    end
    st = State.from_state(state)
    out = +""
    # (the State's depth back where it was when the walk raises, as json's
    # generate_json leaves it)
    depth = st.depth
    begin
      st.__emit(obj, out)
    ensure
      st.depth = depth
    end
    out
  end

  # `x.to_json(arg)` and `x.to_json(*args)` outside this package come here
  # (desugar_json_state_to_json), with the arguments as the call gave them.
  # own lists the core classes the program reopens with a #to_json of its
  # own (nil for none): their values call it, as CRuby dispatches, rather
  # than json's walk. A program object's own #to_json takes the arguments as
  # given; a core value's continues the State's walk (__to_json).
  # Keywords stay keywords for a program's own #to_json (`to_json(resolver: x)`);
  # a core value's takes them as its one Hash of options, as CRuby's *args does.
  def self.__to_json_call(obj, own, *args, **kw) # :nodoc:
    # (without keywords the call is one with a list alone, which reaches a
    # #to_json the program gives Object too)
    if own && own.any? { |k| obj.is_a?(k) }
      return kw.empty? ? obj.to_json(*args) : obj.to_json(*args, **kw)
    end
    unless obj.instance_of?(Hash) || obj.instance_of?(Array) || obj.instance_of?(String) || obj.is_a?(Integer) ||
           obj.is_a?(Float) || obj.nil? || true.equal?(obj) || false.equal?(obj) || obj.is_a?(Symbol) || obj.is_a?(Regexp)
      if obj.respond_to?(:to_json)
        return kw.empty? ? obj.to_json(*args) : obj.to_json(*args, **kw)
      end
    end
    args = args + [kw] unless kw.empty?
    raise ArgumentError, "wrong number of arguments (given #{args.size}, expected 0..1)" if args.size > 1
    __to_json(obj, args[0])
  end

  class State
    def self.generate(obj, opts = nil, io = nil)
      new(opts).__write(obj, io)
    end

    def self.from_state(opts)
      return opts if opts.is_a?(State)
      return new(opts.to_hash) if opts.respond_to?(:to_hash)
      return new(opts.to_h) if opts.respond_to?(:to_h)
      new
    end

    attr_reader :indent, :space, :space_before, :object_nl, :array_nl, :as_json,
                :max_nesting, :script_safe, :strict, :depth, :buffer_initial_length

    def initialize(opts = nil)
      @indent = ""
      @space = ""
      @space_before = ""
      @object_nl = ""
      @array_nl = ""
      @allow_nan = false
      @ascii_only = false
      @as_json = nil
      @depth = 0
      @buffer_initial_length = 1024
      @script_safe = false
      @strict = false
      @max_nesting = 100
      @allow_duplicate_key = nil
      configure(opts) if opts
    end

    def indent=(v)
      @indent = __layout(v)
      nil
    end

    def space=(v)
      @space = __layout(v)
      nil
    end

    def space_before=(v)
      @space_before = __layout(v)
      nil
    end

    def object_nl=(v)
      @object_nl = __layout(v)
      nil
    end

    def array_nl=(v)
      @array_nl = __layout(v)
      nil
    end

    def as_json=(v)
      if v.is_a?(Proc)
        @as_json = v
      elsif !v.nil? && !false.equal?(v) && !true.equal?(v) && v.respond_to?(:to_proc)
        p = v.to_proc
        raise TypeError, "can't convert #{v.class} to Proc (#{v.class}#to_proc gives #{p.class})" unless p.is_a?(Proc)
        @as_json = p
      else
        what = v.nil? ? "nil" : (false.equal?(v) ? "false" : (true.equal?(v) ? "true" : v.class.to_s))
        raise TypeError, "no implicit conversion of #{what} into Proc"
      end
      nil
    end

    def max_nesting=(depth)
      @max_nesting = __long(depth)
      nil
    end

    def depth=(depth)
      @depth = __long(depth)
      nil
    end

    def buffer_initial_length=(length)
      unless length.is_a?(Integer)
        what = length.nil? ? "nil" : (true.equal?(length) ? "true" : (false.equal?(length) ? "false" : length.class.to_s))
        raise TypeError, "wrong argument type #{what} (expected Integer)"
      end
      @buffer_initial_length = length if length > 0
      nil
    end

    def allow_nan? = @allow_nan
    def ascii_only? = @ascii_only
    def script_safe? = @script_safe
    alias escape_slash? script_safe?
    def strict? = @strict
    def check_circular? = @max_nesting != 0
    def allow_duplicate_key? = @allow_duplicate_key # :nodoc:

    def script_safe=(v)
      @script_safe = v ? true : false
      nil
    end

    def escape_slash = @script_safe
    def escape_slash=(v)
      @script_safe = v ? true : false
      nil
    end

    def strict=(v)
      @strict = v ? true : false
      nil
    end

    def allow_nan=(v)
      @allow_nan = v ? true : false
      nil
    end

    def ascii_only=(v)
      @ascii_only = v ? true : false
      nil
    end

    def configure(opts)
      unless opts.is_a?(Hash)
        if opts.respond_to?(:to_hash)
          opts = opts.to_hash
        elsif opts.respond_to?(:to_h)
          opts = opts.to_h
        else
          raise TypeError, "wrong argument type #{opts.class} (expected Hash)"
        end
      end
      @indent = __layout(opts[:indent]) if opts.key?(:indent)
      @space = __layout(opts[:space]) if opts.key?(:space)
      @space_before = __layout(opts[:space_before]) if opts.key?(:space_before)
      @object_nl = __layout(opts[:object_nl]) if opts.key?(:object_nl)
      @array_nl = __layout(opts[:array_nl]) if opts.key?(:array_nl)
      @allow_nan = opts[:allow_nan] ? true : false if opts.key?(:allow_nan)
      @ascii_only = opts[:ascii_only] ? true : false if opts.key?(:ascii_only)
      aj = opts[:as_json]
      @as_json = aj ? aj.to_proc : nil if opts.key?(:as_json)
      d = opts[:depth]
      @depth = d ? d.to_int : 0 if opts.key?(:depth)
      bl = opts[:buffer_initial_length]
      @buffer_initial_length = bl if bl.is_a?(Integer) && bl > 0
      # script_safe and escape_slash are one setting, read in the options'
      # order as json's generator does: the later of the two wins
      if opts.key?(:script_safe) || opts.key?(:escape_slash)
        opts.each { |k, v| @script_safe = v ? true : false if k == :script_safe || k == :escape_slash }
      end
      if opts.key?(:allow_duplicate_key)
        @allow_duplicate_key = opts[:allow_duplicate_key] ? true : false
      end
      @strict = opts[:strict] ? true : false if opts.key?(:strict)
      if opts.key?(:max_nesting)
        mn = opts[:max_nesting]
        @max_nesting = mn ? mn.to_int : 0
      end
      self
    end
    alias merge configure

    def to_h
      h = {
        indent: @indent, space: @space, space_before: @space_before,
        object_nl: @object_nl, array_nl: @array_nl, as_json: @as_json || false,
        allow_nan: @allow_nan, ascii_only: @ascii_only, max_nesting: @max_nesting,
        script_safe: @script_safe, strict: @strict, depth: @depth,
        buffer_initial_length: @buffer_initial_length
      }
      h[:allow_duplicate_key] = @allow_duplicate_key unless @allow_duplicate_key.nil?
      h
    end
    alias to_hash to_h

    def [](name)
      to_h[name.to_sym]
    end

    def generate(obj, io = nil)
      __write(obj, io)
    end

    # #generate's work, which State.generate does without calling a
    # #generate the program defines, as json's generator does.
    def __write(obj, io) # :nodoc:
      depth = @depth
      out = +""
      begin
        __emit(obj, out)
      ensure
        @depth = depth
      end
      return out if io.nil?
      io.write(out)
      io
    end

    # The walk: one value appended to `out`, from the State's depth. Public
    # for JSON.__to_json; not part of the API.
    def __emit(obj, out) # :nodoc:
      if obj.is_a?(Hash)
        # (an Array or Hash subclass's own #to_json answers for it, as
        # json's generator calls it)
        # (asked of every Hash: instance_of?(Hash) answers true for a Hash
        # subclass's instance)
        u = JSON.__user_json(obj, self, @depth)
        u ? (out << u) : __hash(obj, out)
      elsif obj.is_a?(Array)
        u = obj.instance_of?(Array) ? nil : JSON.__user_json(obj, self, @depth)
        u ? (out << u) : __array(obj, out)
      elsif obj.is_a?(String)
        # (a String subclass's own #to_json answers for it, as json's
        # generator calls it; String's own writes its bytes)
        u = JSON.__user_json(obj, self, @depth)
        out << (u || JSON.__escape(obj, __esc))
      elsif obj.is_a?(Integer)
        out << obj.to_s
      elsif obj.is_a?(Float)
        aj = @as_json
        if aj && @strict && !@allow_nan && !obj.finite?
          # json's generate_json_float: a Coder's block answers for NaN and
          # Infinity; an answer that is the value again is refused below,
          # and another non-finite Float goes to the block in turn
          v = aj.call(obj, false)
          unless v.is_a?(Float) && (v.nan? ? obj.nan? : v == obj)
            depth = __enter
            __emit(v, out)
            @depth = depth - 1
            return out
          end
        end
        out << JSON.__float(obj, @allow_nan ? 1 : 0)
      elsif obj.nil?
        out << "null"
      elsif true.equal?(obj)
        out << "true"
      elsif false.equal?(obj)
        out << "false"
      elsif obj.is_a?(Symbol)
        # json/add/symbol writes {"json_class":"Symbol",...} unless strict
        if !@strict && obj.respond_to?(:as_json)
          __emit(obj.as_json, out)
        else
          # (a reopened Symbol's own #to_json answers for it, as json's
          # generator calls it: the generated program's hook)
          u = @strict ? nil : JSON.__user_json(obj, self, @depth)
          out << (u || JSON.__escape(obj.to_s, __esc))
        end
      elsif !@strict && obj.is_a?(Regexp) && obj.respond_to?(:as_json)
        # (strict, as a Coder is, a Regexp is refused below, as json/add
        # is not consulted there) json/add/regexp's to_json is as_json.to_json(state); a reopened
        # Regexp's #to_json called on a known Regexp is the compiler's
        # builtin, which drops the State, so its as_json is walked here
        __emit(obj.as_json, out)
      elsif obj.is_a?(Fragment)
        # written as it is, strict or not (json's generate_json_fragment)
        out << obj.json
      else
        __object(obj, out)
      end
      out
    end

    private

    def __layout(v)
      return "" if v.nil? || v == false
      unless v.is_a?(String)
        raise TypeError, "wrong argument type #{true.equal?(v) ? "true" : v.class} (expected String)"
      end
      v
    end

    # A nesting count: nil and false are 0, anything else converts to an Integer.
    def __long(v)
      return 0 unless v
      return v if v.is_a?(Integer)
      unless v.respond_to?(:to_int)
        raise TypeError, "no implicit conversion of #{true.equal?(v) ? "true" : v.class} into Integer"
      end
      n = v.to_int
      raise TypeError, "can't convert #{v.class} to Integer (#{v.class}#to_int gives #{n.class})" unless n.is_a?(Integer)
      n
    end

    def __esc
      (@ascii_only ? 1 : 0) | (@script_safe ? 2 : 0)
    end

    def __object(obj, out)
      if @strict
        aj = @as_json
        raise ::JSON::GeneratorError, "#{obj.class} not allowed in JSON" unless aj
        v = aj.call(obj, false)
        unless v.is_a?(Hash) || v.is_a?(Array) || v.is_a?(String) || v.is_a?(Integer) ||
               v.is_a?(Float) || v.nil? || true.equal?(v) || false.equal?(v) || v.is_a?(Symbol) ||
               v.is_a?(Fragment)
          raise ::JSON::GeneratorError, "#{v.class} returned by #{aj} not allowed in JSON"
        end
        __emit(v, out)
      elsif obj.respond_to?(:to_json)
        depth = @depth
        # (a program's #to_json through the generated hook, with this State,
        # which raises Check_Type's TypeError for an answer that is not a
        # String, as json's generator does)
        r = JSON.__user_call(obj, self, depth)
        if r.nil?
          r = obj.to_json(self)
          unless r.is_a?(String)
            raise TypeError, "wrong argument type #{r.nil? || r == true || r == false ? r.inspect : r.class} (expected String)"
          end
        end
        out << r
        @depth = depth
      else
        out << JSON.__escape(obj.to_s, __esc)
      end
    end

    # Layout as json's C generator writes it (generate_json_object): each
    # pair after object_nl and the indent; the closing brace on its own line
    # only when object_nl is set.
    def __hash(h, out)
      __duplicate_keys(h) if @allow_duplicate_key == false
      depth = __enter
      if h.empty?
        @depth = depth - 1
        out << "{}"
        return
      end
      onl = @object_nl
      ind = @indent
      out << "{"
      first = true
      h.each do |k, v|
        out << "," unless first
        first = false
        out << onl unless onl.empty?
        out << ind * depth unless ind.empty?
        __key(k, out)
        out << @space_before << ":" << @space
        __emit(v, out)
        @depth = depth
      end
      @depth = depth - 1
      unless onl.empty?
        out << onl
        out << ind * (depth - 1) unless ind.empty?
      end
      out << "}"
    end

    # allow_duplicate_key: false, as json's generator checks it: only a Hash
    # whose keys are of more than one type (on_mixed_keys_hash), where two
    # keys may write the same name
    def __duplicate_keys(h)
      first = nil
      mixed = false
      h.each_key do |k|
        t = k.is_a?(String) ? String : k.is_a?(Symbol) ? Symbol : k.class
        if first.nil?
          first = t
        elsif t != first
          mixed = true
          break
        end
      end
      return unless mixed
      seen = {}
      h.each_key do |k|
        ks = k.to_s
        raise ::JSON::GeneratorError, "detected duplicate key #{ks.inspect} in #{h.inspect}" if seen[ks]
        seen[ks] = true
      end
    end

    # depth + 1, checked against max_nesting as json's increase_depth does
    def __enter
      depth = @depth + 1
      mn = @max_nesting
      if mn != 0 && depth > mn
        raise ::JSON::NestingError, "nesting of #{depth - 1} is too deep. Did you try to serialize objects with circular references?"
      end
      @depth = depth
      depth
    end

    def __key(k, out)
      if k.instance_of?(String)
        out << JSON.__escape(k, __esc)
      elsif k.is_a?(String)
        # json's convert_string_subclass: a String subclass key is its #to_s
        __key_text(k, __to_s(k), out)
      elsif k.is_a?(Symbol)
        out << JSON.__escape(k.to_s, __esc)
      else
        if @strict
          raise ::JSON::GeneratorError, "#{k.class} not allowed as object key in JSON" unless @as_json
          k = @as_json.call(k, true)
          raise ::JSON::GeneratorError, "#{k.class} not allowed as object key in JSON" unless k.is_a?(String) || k.is_a?(Symbol)
        end
        __key_text(k, __to_s(k), out)
      end
    end

    # k.to_s, as the class of a String, Array or Hash subclass instance
    # answers it (which a call here does not reach)
    def __to_s(k)
      r = JSON.__user_to_s(k)
      r ? r[0] : k.to_s
    end

    # a key's #to_s answer as json_object_i writes it: a String as is, a
    # String subclass instance as a value (its own #to_json), anything else
    # rb_convert_type's TypeError
    def __key_text(k, ks, out)
      unless ks.is_a?(String)
        raise TypeError, "can't convert #{k.class} to String (#{k.class}#to_s gives #{ks.class})"
      end
      # (a hook that sets state.depth leaves the walk's depth as it was, as
      # json's generator keeps its own)
      depth = @depth
      u = ks.instance_of?(String) ? nil : JSON.__user_json(ks, self, depth)
      @depth = depth
      out << (u || JSON.__escape(ks, __esc))
    end

    # generate_json_array: every element indented when indent is set, the
    # closing bracket on its own line only when array_nl is.
    def __array(a, out)
      depth = __enter
      if a.empty?
        @depth = depth - 1
        out << "[]"
        return
      end
      anl = @array_nl
      ind = @indent
      out << "["
      out << anl unless anl.empty?
      first = true
      a.each do |v|
        unless first
          out << ","
          out << anl unless anl.empty?
        end
        first = false
        out << ind * depth unless ind.empty?
        __emit(v, out)
        @depth = depth
      end
      @depth = depth - 1
      unless anl.empty?
        out << anl
        out << ind * (depth - 1) unless ind.empty?
      end
      out << "]"
    end
  end

  # ---- load, dump, Coder ----------------------------------------------

  # The options dump, load and unsafe_load start from, for a program to change.
  def self.dump_default_options
    @dump_default_options ||= { max_nesting: false, allow_nan: true }
  end

  def self.dump_default_options=(options)
    @dump_default_options = options
  end

  def self.load_default_options
    @load_default_options ||= { allow_nan: true, allow_blank: true, create_additions: nil }
  end

  def self.load_default_options=(options)
    @load_default_options = options
  end

  def self.unsafe_load_default_options
    @unsafe_load_default_options ||= { max_nesting: false, allow_nan: true, allow_blank: true, create_additions: true }
  end

  def self.unsafe_load_default_options=(options)
    @unsafe_load_default_options = options
  end

  # The names json keeps for its older callers. (restore names JSON: a bare
  # `load` may be Kernel's to the compiler, which then runs no class-body macro)
  def self.restore(source, proc = nil, options = nil) = JSON.load(source, proc, options)
  def self.unparse(obj, opts = nil) = generate(obj, opts)
  def self.fast_unparse(obj, opts = nil) = generate(obj, opts)
  def self.pretty_unparse(obj, opts = nil) = pretty_generate(obj, opts)

  def self.load(source, proc = nil, options = nil)
    if proc && options.nil? && proc.is_a?(Hash)
      options = proc
      proc = nil
    end
    __load(source, proc, load_default_options.dup, options)
  end

  def self.unsafe_load(source, proc = nil, options = nil)
    if proc && options.nil? && proc.is_a?(Hash)
      options = proc
      proc = nil
    end
    __load(source, proc, unsafe_load_default_options.dup, options)
  end

  def self.__load(source, proc, defaults, options) # :nodoc:
    opts = defaults
    options.each { |k, v| opts[k] = v } if options
    unless source.is_a?(String)
      if source.respond_to?(:to_str)
        source = source.to_str
      elsif source.respond_to?(:to_io)
        source = source.to_io.read
      elsif source.respond_to?(:read)
        source = source.read
      end
    end
    source = "null" if opts[:allow_blank] && (source.nil? || source.empty?)
    opts[:on_load] = proc.to_proc if proc
    parse(source, opts)
  end

  def self.[](object, opts = nil)
    if object.is_a?(String)
      return parse(object, opts)
    elsif object.respond_to?(:to_str)
      str = object.to_str
      return parse(str, opts) if str.is_a?(String)
    end
    generate(object, opts)
  end

  # json's module functions: JSON.parse and the rest are also private
  # methods of whatever includes JSON (ruby/json's tests `include JSON` and
  # call a bare parse). Each forwards to the module method, whose body calls
  # the package's own helpers on JSON.
  def dump(obj, io = nil, limit = nil, kwargs = nil) = JSON.dump(obj, io, limit, kwargs)
  def parse(source, opts = nil) = JSON.parse(source, opts)
  def parse!(source, opts = nil) = JSON.parse!(source, opts)
  def load_file(path, opts = nil) = JSON.load_file(path, opts)
  def load_file!(path, opts = nil) = JSON.load_file!(path, opts)
  def generate(obj, opts = nil) = JSON.generate(obj, opts)
  def fast_generate(obj, opts = nil) = JSON.fast_generate(obj, opts)
  def pretty_generate(obj, opts = nil) = JSON.pretty_generate(obj, opts)
  def load(source, proc = nil, options = nil) = JSON.load(source, proc, options)
  def unsafe_load(source, proc = nil, options = nil) = JSON.unsafe_load(source, proc, options)
  def restore(source, proc = nil, options = nil) = JSON.load(source, proc, options)
  def unparse(obj, opts = nil) = JSON.generate(obj, opts)
  def fast_unparse(obj, opts = nil) = JSON.generate(obj, opts)
  def pretty_unparse(obj, opts = nil) = JSON.pretty_generate(obj, opts)
  private :dump, :parse, :parse!, :load_file, :load_file!, :generate, :fast_generate, :pretty_generate, :load, :unsafe_load

  class Coder
    def initialize(options = nil, &as_json)
      opts = { strict: true }
      options.each { |k, v| opts[k] = v } if options
      opts[:strict] = true
      opts[:as_json] = as_json if as_json
      @options = opts
      @state = State.new(opts)
    end

    def dump(object, io = nil)
      @state.generate(object, io)
    end
    alias generate dump

    def load(source)
      Parser.new(source, @options).parse
    end
    alias parse load

    # (`self.load`: a receiverless `load` is taken for Kernel#load, a
    # file the compiler has not seen; this is the Coder's own)
    def load_file(path)
      self.load(File.read(path))
    end
  end
end

module Kernel
  private

  def JSON(object, opts = nil)
    JSON[object, opts]
  end

  # Prints each object's JSON text on a line, or (jj) in the pretty form.
  def j(*objs)
    objs.each { |obj| puts JSON.generate(obj, allow_nan: true, max_nesting: false) }
    nil
  end

  def jj(*objs)
    objs.each { |obj| puts JSON.pretty_generate(obj, allow_nan: true, max_nesting: false) }
    nil
  end
end

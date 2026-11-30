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
  native_func :generate, [:any], :string, "sp_json_val"
  native_func :__dump,   [:any, :int], :string, "sp_json_dump"
  native_func :__parse,  [:string, :int, :int], :any, "sp_json_parse_flags"
  native_func :pretty_generate, [:any], :string, "sp_json_pretty"

  # JSON.dump(obj[, io][, limit]), as CRuby's: an Integer second argument is
  # the nesting limit (past it, ArgumentError "exceed depth limit"), an IO
  # one gets the text written and is the answer; there is no 100-level cap
  # but that limit, and NaN / Infinity are written out (dump's allow_nan).
  def self.dump(obj, io = nil, limit = nil)
    if limit.nil? && io.is_a?(Integer)
      limit = io
      io = nil
    end
    text = __dump(obj, limit || 0)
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
  PARSE_DUPLICATES = 1 # :nodoc:
  PARSE_NAN = 2 # :nodoc:
  PARSE_TRAILING = 4 # :nodoc:
  PARSE_CONTROL = 8 # :nodoc:
  PARSE_SYMBOLIZE = 16 # :nodoc:

  def self.parse(source, opts = nil)
    Parser.new(source, opts).parse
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
      @source = __string(source)
      @max_nesting = 100
      @flags = PARSE_DUPLICATES
      @loader = nil
      __configure(opts) if opts
    end

    def source
      @source.dup
    end

    def parse
      tree = JSON.__parse(@source, @max_nesting, @flags)
      loader = @loader
      return tree if loader.nil?
      loader.walk(tree)
    end

    private

    def __configure(opts)
      @max_nesting = __nesting(opts[:max_nesting]) if opts.key?(:max_nesting)
      __flag(PARSE_DUPLICATES, opts[:allow_duplicate_key]) if opts.key?(:allow_duplicate_key)
      __flag(PARSE_NAN, opts[:allow_nan])
      __flag(PARSE_TRAILING, opts[:allow_trailing_comma])
      __flag(PARSE_CONTROL, opts[:allow_control_characters])
      __flag(PARSE_SYMBOLIZE, opts[:symbolize_names])
      dc = opts[:decimal_class]
      if dc && dc != Float
        raise ArgumentError, "unsupported JSON.parse option: decimal_class"
      end
      object_class = opts[:object_class]
      object_class = nil if object_class == Hash
      array_class = opts[:array_class]
      array_class = nil if array_class == Array
      additions = opts[:create_additions] ? true : false
      if additions && opts[:symbolize_names]
        raise ArgumentError, "options :symbolize_names and :create_additions cannot be  used in conjunction"
      end
      on_load = opts[:on_load]
      if object_class || array_class || additions || on_load
        @loader = Loader.new(object_class, array_class, additions, opts[:match_string], on_load)
      end
    end

    # the source as StringValue reads it
    def __string(v)
      return v if v.is_a?(String)
      return v.to_str if v.respond_to?(:to_str)
      what = v.nil? ? "nil" : v == true ? "true" : v == false ? "false" : v.class.to_s
      raise TypeError, "no implicit conversion of #{what} into String"
    end

    # max_nesting as json's parser reads it: false or nil turns the check
    # off, anything else converts as a C int does (rb_num2int).
    def __nesting(v)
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

    def __flag(bit, on)
      @flags = on ? (@flags | bit) : (@flags & ~bit)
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
        if @on_load
          # json's parser passes each key through on_load too, ahead of
          # its value, and builds the object from what comes back
          h = {}
          v.each do |k, x|
            nk = __call_on_load(k)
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

    def call(v)
      oc = @object_class
      if oc && v.is_a?(Hash)
        v = __object(oc, v)
      end
      ac = @array_class
      if ac && v.is_a?(Array)
        a = ac.new
        v.each { |x| a << x }
        v = a
      end
      v = __addition(v) if @additions
      __call_on_load(v)
    end

    private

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
      klass = begin
        Object.const_get(path)
      rescue NameError => e
        raise ArgumentError, "can't get const #{path}: #{e}"
      end
      klass.respond_to?(:json_create) ? klass.json_create(v) : v
    end
  end

  def self.create_id
    "json_class"
  end
end

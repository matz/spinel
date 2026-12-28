# psych.rb -- YAML of objects: what Psych loads and dumps beyond the plain
# values of the package.
#
# A compiled program cannot make an object of a class it reads as text, so
# spinel's psych package raises for a tag that builds one and for a value
# that is dumped under a tag. Fluxpinel loads this file after the package
# (src/load.c). The parser and the emitter are the package's, over nodes
# here (Psych::Nodes), with the anchor, the tag and the style of each. The
# visitors follow Psych::Visitors::ToRuby and YAMLTree of CRuby's psych
# 5.3.1. A source with no tag, anchor or alias keeps to the package's
# parser, which builds the values as it reads.
require "date"

module Psych
  class Omap < ::Hash
  end

  class Set < ::Hash
  end

  SET_INITIALIZE = ::Set.instance_method(:initialize)

  module Nodes
    class Node
      attr_accessor :anchor, :tag
      attr_reader :children

      def scalar? = false
      def sequence? = false
      def mapping? = false
      def alias? = false
    end

    class Scalar < Node
      ANY = 0
      PLAIN = 1
      SINGLE_QUOTED = 2
      DOUBLE_QUOTED = 3
      LITERAL = 4
      FOLDED = 5

      attr_accessor :value, :plain, :quoted, :style

      def initialize(value, anchor = nil, tag = nil, plain = true, quoted = false, style = ANY)
        @value = value
        @anchor = anchor
        @tag = tag
        @plain = plain
        @quoted = quoted
        @style = style
      end

      def scalar? = true
    end

    class Sequence < Node
      ANY = 0
      BLOCK = 1
      FLOW = 2

      attr_accessor :implicit, :style

      def initialize(anchor = nil, tag = nil, implicit = true, style = BLOCK)
        @children = []
        @anchor = anchor
        @tag = tag
        @implicit = implicit
        @style = style
      end

      def sequence? = true
    end

    class Mapping < Node
      ANY = 0
      BLOCK = 1
      FLOW = 2

      attr_accessor :implicit, :style

      def initialize(anchor = nil, tag = nil, implicit = true, style = BLOCK)
        @children = []
        @anchor = anchor
        @tag = tag
        @implicit = implicit
        @style = style
      end

      def mapping? = true
    end

    class Alias < Node
      def initialize(anchor)
        @anchor = anchor
      end

      def alias? = true
    end
  end

  # What an object's encode_with fills in and its init_with reads.
  class Coder
    attr_accessor :tag, :style, :implicit, :object
    attr_reader :type, :seq

    def initialize(tag)
      @map = {}
      @seq = []
      @implicit = false
      @type = :map
      @tag = tag
      @style = Nodes::Mapping::BLOCK
      @scalar = nil
      @object = nil
    end

    def scalar(*args)
      if args.length > 0
        warn "#{caller[0]}: Coder#scalar(a,b,c) is deprecated" if $VERBOSE
        @tag, @scalar, _ = args
        @type = :scalar
      end
      @scalar
    end

    def map(tag = @tag, style = @style)
      @tag = tag
      @style = style
      yield self if block_given?
      @map
    end

    def represent_scalar(tag, value)
      self.tag = tag
      self.scalar = value
    end

    def represent_seq(tag, list)
      @tag = tag
      self.seq = list
    end

    def represent_map(tag, map)
      @tag = tag
      self.map = map
    end

    def represent_object(tag, obj)
      @tag = tag
      @type = :object
      @object = obj
    end

    def scalar=(value)
      @type = :scalar
      @scalar = value
    end

    def map=(map)
      @type = :map
      @map = map
    end

    def []=(k, v)
      @type = :map
      @map[k] = v
    end
    alias add []=

    def [](k)
      @type = :map
      @map[k]
    end

    def seq=(list)
      @type = :seq
      @seq = list
    end
  end

  # ---- loading ----

  # The package's parser with nodes for values: a Hash that it fills in is
  # keyed by the key nodes, so equal keys stay apart until the load.
  class SpNodeParser < SpParser
    def document
      found, node = parse_stream
      [found, to_node(node)]
    end

    def to_node(v)
      case v
      when nil then Nodes::Scalar.new("")
      when ::Hash
        node = Nodes::Mapping.new
        v.each { |k, e| node.children << k << e }
        node
      when ::Array
        node = Nodes::Sequence.new
        v.each { |e| node.children << to_node(e) }
        node
      else v
      end
    end

    def resolve_plain(text) = Nodes::Scalar.new(text)

    def parse_quoted(parent) = Nodes::Scalar.new(super, nil, nil, false, true)

    def parse_block_scalar(parent) = Nodes::Scalar.new(super, nil, nil, false, true)

    def parse_block_mapping(indent, keyed = false, first_key = nil) = to_node(super)

    def parse_block_sequence(indent, indentless = false) = to_node(super)

    def parse_flow_mapping(depth) = to_node(super)

    def parse_flow_sequence(depth) = to_node(super)

    def store(h, key, value, _plain_key)
      h[to_node(key)] = to_node(value)
    end

    def claim_anchor(_v)
    end

    def set_anchor(anchor, value)
      return unless anchor
      value ? value.anchor = anchor : @empty_anchor = anchor
    end

    # (an anchor in a flow collection can have an empty node)
    def parse_flow_node(depth)
      node = super
      return node if node
      node = to_node(nil)
      node.anchor = @empty_anchor
      @empty_anchor = nil
      node
    end

    def finish_node(value, anchor, tag)
      value = apply_tag(tag, value) if tag
      value = to_node(value) if anchor
      set_anchor(anchor, value)
      value
    end

    # (a tagged scalar comes as [:sp_tagged_text, text or its node])
    def apply_tag(tag, value)
      value = value[1] if value.is_a?(::Array)
      node = value.is_a?(::String) ? Nodes::Scalar.new(value) : to_node(value)
      node.tag = expand_tag(tag)
      node.quoted = false if node.scalar?
      node
    end

    def parse_alias = Nodes::Alias.new(anchor_name("an alias"))
  end

  # Psych::ClassLoader: the class that a tag gives the path of.
  class SpResolver
    def resolve_class(path)
      return nil if path.nil? || path.empty?
      raise DisallowedClass.new("load", path) unless permits?(path)
      begin
        path_to_class(path)
      rescue ArgumentError, NameError => e
        begin
          path_to_class("Struct::#{path}")
        rescue ArgumentError, NameError
          raise e
        end
      end
    end

    def path_to_class(path)
      at = 0
      path.split("::", -1).inject(::Object) do |mod, part|
        at += part.length
        unless part.match?(/\A[[:upper:]]\w*\z/) && mod.const_defined?(part, false)
          at += 2 if at < path.length
          raise ArgumentError, "undefined class/module #{path[0, at]}"
        end
        found = mod.const_get(part, false)
        raise TypeError, "#{path[0, at]} does not refer to class/module" unless found.is_a?(::Module)
        at += 2
        found
      end
    end
  end

  module Visitors
    class ToRuby
      DATA_INITIALIZE = ::Data.instance_method(:initialize)
      MERGER = SpParser.allocate   # (its merge_into is the package's `<<`)

      def initialize(resolver, aliases: true, symbolize_names: false, freeze: false)
        @res = resolver
        @aliases = aliases
        @symbolize_names = symbolize_names
        @freeze = freeze
        @st = {}
        @load_tags = Psych.load_tags
        @domain_types = Psych.domain_types
      end

      def accept(node)
        result =
          if node.scalar? then register(node, deserialize(node))
          elsif node.mapping? then visit_mapping(node)
          elsif node.sequence? then visit_sequence(node)
          else visit_alias(node)
          end

        unless @domain_types.empty? || !node.tag
          key = node.tag.sub(/^[!\/]*/, "").sub(/(,\d+)\//, '\1:')
          key = "tag:#{key}" unless key.match?(/^(?:tag:|x-private)/)
          if @domain_types.key?(key)
            value, block = @domain_types[key]
            result = block.call(value, result)
          end
        end

        result = deduplicate(result).freeze if @freeze && !result.is_a?(::Module)
        result
      end

      private

      def visit_alias(node)
        raise AliasesNotEnabled unless @aliases
        @st.fetch(node.anchor) { raise AnchorNotDefined, node.anchor }
      end

      def register(node, object)
        @st[node.anchor] = object if node.anchor
        object
      end

      # The object of a class in Psych.load_tags, whose init_with reads a coder.
      def load_tagged(klass, node)
        instance = klass.allocate
        if instance.respond_to?(:init_with)
          coder = Coder.new(node.tag)
          yield coder
          instance.init_with(coder)
        end
        instance
      end

      def deserialize(node)
        text = node.value
        tag = node.tag
        unless tag
          return node.quoted ? text : @res.tokenize(text)
        end
        klass = @res.resolve_class(@load_tags[tag])
        return load_tagged(klass, node) { |coder| coder.scalar = text } if klass

        case tag
        when "!binary", "tag:yaml.org,2002:binary"
          text.unpack1("m")
        when /^!(?:str|ruby\/string)(?::(.*))?$/, "tag:yaml.org,2002:str"
          klass = resolve_subclass($1, ::String)
          klass ? klass.allocate.replace(text) : text
        when "!ruby/object:BigDecimal"
          require "bigdecimal" if @res.permits?("BigDecimal")
          @res.resolve_class("BigDecimal")
          unless text.match?(/\A\d+:/)
            raise TypeError, "load failed: invalid character in the marshaled string"
          end
          BigDecimal(text.sub(/\A\d+:/, ""))
        when "!ruby/object:DateTime"
          @res.resolve_class("DateTime")
          @res.resolve_class("Time")
          t = @res.parse_time(text)
          DateTime.civil(t.year, t.month, t.day, t.hour, t.min, t.sec, Rational(t.utc_offset, 86400)) +
            (t.subsec / 86400)
        when "!ruby/encoding"
          @res.resolve_class("Encoding").find(text)
        when "!ruby/object:Complex"
          @res.resolve_class("Complex")
          Complex(text)
        when "!ruby/object:Rational"
          @res.resolve_class("Rational")
          Rational(text)
        when "!ruby/class", "!ruby/module"
          @res.resolve_class(text)
        when "tag:yaml.org,2002:float", "!float"
          Float(@res.tokenize(text))
        when "!ruby/regexp"
          regexp(text)
        when "!ruby/range"
          klass = @res.resolve_class("Range")
          low, dots, high = text.split(/([.]{2,3})/, 2)
          raise ArgumentError, "bad value for range" unless dots
          klass.new(@res.tokenize(low), @res.tokenize(high), dots == "...")
        when /^!ruby\/sym(bol)?:?(.*)?$/
          @res.symbolize(text)
        else
          @res.tokenize(text)
        end
      end

      def regexp(text)
        klass = @res.resolve_class("Regexp")
        m = /^\/(?<string>.*)\/(?<options>[mixn]*)$/m.match(text)
        options = 0
        m[:options].each_char do |c|
          options |=
            case c
            when "x" then ::Regexp::EXTENDED
            when "i" then ::Regexp::IGNORECASE
            when "m" then ::Regexp::MULTILINE
            else ::Regexp::NOENCODING
            end
        end
        klass.new(m[:string].gsub('\/', "/"), options)
      end

      def visit_sequence(node)
        tag = node.tag
        return fill_list(node, register(node, [])) unless tag
        klass = @res.resolve_class(@load_tags[tag])
        return load_tagged(klass, node) { |coder| coder.seq = node.children.map { |c| accept(c) } } if klass

        case tag
        when "!omap", "tag:yaml.org,2002:omap"
          map = register(node, @res.resolve_class("Psych::Omap").new)
          node.children.each do |c|
            unless c.children && c.children.length == 2
              raise TypeError, "Invalid !omap entry: expected a single key/value pair"
            end
            map[accept(c.children[0])] = accept(c.children[1])
          end
          map
        when /^!(?:seq|ruby\/array):(.*)$/
          fill_list(node, register(node, resolve_subclass($1, ::Array).allocate))
        else
          fill_list(node, register(node, []))
        end
      end

      def fill_list(node, list)
        node.children.each { |c| list.push(accept(c)) }
        list
      end

      def visit_mapping(node)
        tag = node.tag
        return revive_hash(register(node, {}), node) unless tag
        return revive(@res.resolve_class(@load_tags[tag]), node) if @load_tags[tag]

        case tag
        when /^!ruby\/struct:?(.*)?$/
          revive_struct(resolve_subclass($1, ::Struct), node)
        when /^!ruby\/data(-with-ivars)?(?::(.*))?$/
          with_ivars = $1
          revive_data(resolve_subclass($2, ::Data), node, with_ivars)
        when /^!ruby\/object:?(.*)?$/
          name = $1
          if name == "Complex"
            @res.resolve_class("Complex")
            h = pairs(node)
            register(node, Complex(h["real"], h["image"]))
          elsif name == "Rational"
            @res.resolve_class("Rational")
            h = pairs(node)
            register(node, Rational(h["numerator"], h["denominator"]))
          elsif name == "Hash"
            revive_hash(register(node, {}), node)
          else
            revive(@res.resolve_class(name) || @res.resolve_class("Object"), node)
          end
        when /^!(?:str|ruby\/string)(?::(.*))?$/, "tag:yaml.org,2002:str"
          revive_string(resolve_subclass($1, ::String), node)
        when /^!ruby\/array:(.*)$/
          list = register(node, resolve_subclass($1, ::Array).allocate)
          members = pairs(node)
          list.replace(members["internal"])
          members["ivars"].each { |ivar, v| list.instance_variable_set(ivar, v) }
          list
        when "!ruby/range"
          klass = @res.resolve_class("Range")
          h = pairs(node)
          register(node, klass.new(h["begin"], h["end"], h["excl"]))
        when /^!ruby\/exception:?(.*)?$/
          klass = resolve_subclass($1, ::Exception) || @res.resolve_class("Exception")
          h = pairs(node)
          # (the message without a call of the class's own initialize)
          e = klass.allocate.exception(h.delete("message"))
          e.set_backtrace(h.delete("backtrace")) if h.key?("backtrace")
          init_with(e, h, node)
        when "!set", "tag:yaml.org,2002:set"
          fill_map(node, register(node, @res.resolve_class("Psych::Set").new))
        when "!omap", "tag:yaml.org,2002:omap"
          fill_map(node, register(node, @res.resolve_class("Psych::Omap").new))
        when /^!ruby\/hash-with-ivars(?::(.*))?$/
          klass = resolve_subclass($1, ::Hash)
          hash = register(node, klass ? klass.allocate : {})
          node.children.each_slice(2) do |key, value|
            case key.value
            when "elements" then revive_hash(hash, value)
            when "ivars"
              value.children.each_slice(2) { |k, v| hash.instance_variable_set(accept(k), accept(v)) }
            end
          end
          hash
        when /^!(?:map|ruby\/hash):(.*)$/
          revive_hash(register(node, resolve_subclass($1, ::Hash).allocate), node)
        when /^!ruby\/marshalable:(.*)$/
          name = $1
          obj = register(node, @res.resolve_class(name).allocate)
          if obj.respond_to?(:init_with)
            init_with(obj, revive_hash({}, node), node)
          elsif obj.respond_to?(:marshal_load)
            obj.marshal_load(node.children.map { |c| accept(c) })
            obj
          else
            raise ArgumentError, "Cannot deserialize #{name}"
          end
        else
          revive_hash(register(node, {}), node)
        end
      end

      def pairs(node) = fill_map(node, {})

      def fill_map(node, map)
        node.children.each_slice(2) { |k, v| map[accept(k)] = accept(v) }
        map
      end

      def revive_struct(klass, node)
        unless klass
          klass = @res.resolve_class("Struct")
          h = pairs(node)
          return register(node, klass.new(*h.keys.map { |k| @res.symbolize(k) }).new(*h.values))
        end
        s = register(node, klass.allocate)
        members = s.members.map { |x| @res.symbolize(x.to_s) }
        rest = {}
        node.children.each_slice(2) do |k, v|
          member = accept(k)
          value = accept(v)
          if members.include?(@res.symbolize(member.to_s))
            s.__send__("#{member}=", value)
          else
            rest[member.to_s.sub(/^@/, "")] = value
          end
        end
        init_with(s, rest, node)
      end

      def revive_data(klass, node, with_ivars)
        data = register(node, klass.allocate) if klass
        members = {}
        ivars = {}
        if with_ivars
          node.children.each_slice(2) do |type, vars|
            case accept(type)
            when "members"
              data_members(members, vars)
              data ||= anonymous_data(node, members)
            when "ivars" then revive_hash(ivars, vars)
            end
          end
        else
          data_members(members, node)
        end
        data ||= anonymous_data(node, members)
        ivars.each { |ivar, v| data.instance_variable_set(ivar, v) }
        DATA_INITIALIZE.bind_call(data, **members)
        data.freeze
      end

      def data_members(members, node)
        node.children.each_slice(2) do |k, v|
          key = accept(k)
          members[@res.symbolize(key.to_s)] = accept(v)
        end
      end

      def anonymous_data(node, members)
        register(node, @res.resolve_class("Data").define(*members.keys).allocate)
      end

      def revive_string(klass, node)
        string = nil
        ivars = {}
        node.children.each_slice(2) do |k, v|
          key = accept(k)
          value = accept(v)
          if key == "str"
            raise TypeError, "Invalid tag: expected a String for str, got #{value.class}" unless value.is_a?(::String)
            string = register(node, klass ? klass.allocate.replace(value) : value)
          else
            ivars[key.to_s.sub(/^@/, "")] = value
          end
        end
        raise TypeError, "Invalid tag: missing str" if string.nil? && !ivars.empty?
        init_with(string, ivars, node)
      end

      def revive(klass, node)
        s = register(node, klass.allocate)
        init_with(s, revive_hash({}, node, true), node)
      end

      def init_with(obj, h, node)
        if obj.respond_to?(:init_with)
          c = Coder.new(node.tag)
          c.map = h
          obj.init_with(c)
        else
          h.each { |k, v| obj.instance_variable_set(:"@#{k}", v) }
        end
        obj
      end

      def revive_hash(hash, node, tagged = false)
        node.children.each_slice(2) do |k, v|
          key = accept(k)
          val = accept(v)
          if key == "<<" && k.scalar? && !k.quoted && (k.tag.nil? || k.tag == "tag:yaml.org,2002:merge")
            maps = v.sequence? ? val.reverse : v.scalar? ? [nil] : [val]
            if maps.all?(::Hash)
              maps.each { |m| MERGER.merge_into(hash, m) }
              next
            end
          elsif !tagged && @symbolize_names && key.is_a?(::String)
            key = key.to_sym
          elsif !@freeze
            key = deduplicate(key)
          end
          hash[key] = val
        end
        hash
      end

      def deduplicate(key) = key.is_a?(::String) ? -key : key

      # A tag for a subclass of a core class takes no other class.
      def resolve_subclass(path, parent)
        klass = @res.resolve_class(path)
        if klass && !(klass <= parent)
          raise ArgumentError, "Invalid tag: expected a subclass of #{parent}, got #{klass}"
        end
        klass
      end
    end

    # ---- dumping ----

    # The nodes of an object. An object met again is an alias of its first
    # node, which takes an anchor then. The method for a class is the
    # visit_<Class> of the class or of its nearest superclass with one.
    class YAMLTree
      attr_reader :root

      def initialize(resolver, options)
        @res = resolver
        @node_of = {}.compare_by_identity
        @last_id = 0
        @stringify_names = options[:stringify_names]
        @line_width = options[:line_width]
        @line_width = nil if @line_width == -1
        if @line_width && @line_width < 0
          raise ArgumentError, "Invalid line_width #{@line_width}, must be non-negative or -1 for unlimited."
        end
        @into = nil
        @dispatch = {}.compare_by_identity
      end

      def push(object)
        accept(object)
        self
      end
      alias << push

      def accept(target)
        if (node = @node_of[target])
          node.anchor ||= (@last_id += 1).to_s
          return add(Nodes::Alias.new(node.anchor))
        end
        if target.respond_to?(:encode_with)
          dump_coder(target)
        else
          klass = target.class
          __send__(@dispatch[klass] ||= visitor(klass), target)
        end
      end

      def visit_Psych_Omap(o)
        sequence(o, "tag:yaml.org,2002:omap", false) { o.each { |k, v| visit_Hash({ k => v }) } }
      end

      def visit_Encoding(o)
        scalar(o.name, "!ruby/encoding", false, false)
      end

      def visit_Object(o)
        mapping(o, object_tag(o), false) { dump_ivars(o) }
      end
      alias visit_Delegator visit_Object

      def visit_Data(o)
        ivars = o.instance_variables
        members = -> { o.members.each { |m| scalar(m.to_s); accept(o.__send__(m)) } }
        if ivars.empty?
          mapping(o, tag_for("!ruby/data", o), false, &members)
        else
          mapping(o, tag_for("!ruby/data-with-ivars", o), false) do
            accept("members")
            mapping(nil, nil, true, &members)
            accept("ivars")
            mapping(nil, nil, true) { ivars.each { |iv| accept(iv.to_s); accept(o.instance_variable_get(iv)) } }
          end
        end
      end

      def visit_Struct(o)
        mapping(o, tag_for("!ruby/struct", o), false) do
          o.members.each { |m| scalar(m.to_s); accept(o[m]) }
          dump_ivars(o)
        end
      end

      def visit_Exception(o)
        mapping(nil, "!ruby/exception:#{o.class.name}", false) do
          scalar("message")
          accept(o.message.to_s)
          scalar("backtrace")
          accept(o.backtrace)
          dump_ivars(o)
        end
      end

      def visit_Regexp(o)
        register(o, scalar(o.inspect, "!ruby/regexp", false, false))
      end

      def visit_Date(o)
        register(o, scalar(o.strftime("%Y-%m-%d")))
      end

      def visit_DateTime(o)
        t = o.italy
        register(o, scalar(format_time(t, t.offset.zero?), "!ruby/object:DateTime", false, false))
      end

      def visit_Time(o)
        register(o, scalar(format_time(o, o.utc?)))
      end

      def visit_Rational(o)
        mapping(o, "!ruby/object:Rational", false) do
          ["denominator", o.denominator.to_s, "numerator", o.numerator.to_s].each { |m| scalar(m) }
        end
      end

      def visit_Complex(o)
        mapping(o, "!ruby/object:Complex", false) do
          ["real", o.real.to_s, "image", o.imag.to_s].each { |m| scalar(m) }
        end
      end

      def visit_Integer(o)
        scalar(o.to_s)
      end
      alias visit_TrueClass visit_Integer
      alias visit_FalseClass visit_Integer

      def visit_Float(o)
        scalar(o.nan? ? ".nan" : o.infinite? ? (o > 0 ? ".inf" : "-.inf") : o.to_s)
      end

      # BigDecimal#_dump: the digits that its words of nine hold, and to_s
      def visit_BigDecimal(o)
        digits = 9
        if o.finite? && !o.zero?
          _, frac, _, exp = o.split
          digits = ((frac.length - exp).fdiv(9).ceil + exp.fdiv(9).ceil) * 9
        end
        scalar("#{digits}:#{o}", "!ruby/object:BigDecimal", false, false)
      end

      def visit_String(o)
        text = o
        tag = nil
        plain = quoted = true
        style = Nodes::Scalar::PLAIN
        if o.encoding == ::Encoding::ASCII_8BIT && !o.ascii_only?
          text = [o].pack("m0")
          tag = "!binary"
          style = Nodes::Scalar::LITERAL
          plain = quoted = false
        elsif o.match?(/\n(?!\Z)/)
          style = Nodes::Scalar::LITERAL
        elsif o == "<<"
          style = Nodes::Scalar::SINGLE_QUOTED
          tag = "tag:yaml.org,2002:str"
          plain = quoted = false
        elsif o == "y" || o == "Y" || o == "n" || o == "N"
          style = Nodes::Scalar::DOUBLE_QUOTED
        elsif @line_width && o.length > @line_width
          style = Nodes::Scalar::FOLDED
        elsif o.match?(/^[^[:word:]][^"]*$/)
          style = Nodes::Scalar::DOUBLE_QUOTED
        elsif !@res.tokenize(o).is_a?(::String) || o.match?(/\A0[0-7]*[89]/)
          style = Nodes::Scalar::SINGLE_QUOTED
        end

        if o.class == ::String
          scalar(text, tag, plain, quoted, style)
        elsif o.instance_variables.empty? && tag != "!binary"
          scalar(text, "!ruby/string:#{o.class}", false, false, style)
        else
          mapping(o, "!ruby/string:#{o.class}", false) do
            scalar("str")
            scalar(text, tag, plain, quoted, style)
            dump_ivars(o)
          end
        end
      end

      def visit_Module(o)
        raise TypeError, "can't dump anonymous module: #{o}" unless o.name
        register(o, scalar(o.name, "!ruby/module", false, false, Nodes::Scalar::SINGLE_QUOTED))
      end

      def visit_Class(o)
        raise TypeError, "can't dump anonymous class: #{o}" unless o.name
        register(o, scalar(o.name, "!ruby/class", false, false, Nodes::Scalar::SINGLE_QUOTED))
      end

      def visit_Range(o)
        mapping(o, "!ruby/range", false) do
          ["begin", o.begin, "end", o.end, "excl", o.exclude_end?].each { |m| accept(m) }
        end
      end

      def visit_Hash(o)
        return visit_hash_subclass(o) unless o.class == ::Hash
        mapping(o, nil, true) { dump_pairs(o) }
      end

      def visit_Psych_Set(o)
        mapping(o, "!set", false) { dump_pairs(o) }
      end

      def visit_Array(o)
        return visit_array_subclass(o) unless o.class == ::Array
        visit_Enumerator(o)
      end

      def visit_Enumerator(o)
        sequence(o, nil, true) { o.each { |c| accept(c) } }
      end

      def visit_NilClass(_o)
        scalar("", "tag:yaml.org,2002:null")
      end

      def visit_Symbol(o)
        o.empty? ? scalar("", "!ruby/symbol", false, false) : scalar(":#{o}")
      end

      def visit_BasicObject(o)
        tag = Psych.dump_tags[o.class] || "!ruby/marshalable:#{o.class.name}"
        mapping(o, tag, false) { o.marshal_dump.each { |m| accept(m) } }
      end

      private

      def visitor(klass)
        k = klass
        while k
          name = "visit_#{(k.name || "").gsub("::", "_")}"
          return name if respond_to?(name)
          k = k.superclass
        end
        raise TypeError, "can't dump #{klass.name}"
      end

      def add(node)
        @into ? @into << node : @root = node
        node
      end

      def register(target, node)
        @node_of[target] = node
      end

      def scalar(value, tag = nil, plain = true, quoted = false, style = Nodes::Scalar::ANY)
        add(Nodes::Scalar.new(value, nil, tag, plain, quoted, style))
      end

      def sequence(target, tag, implicit, style = Nodes::Sequence::BLOCK, &block)
        collection(target, Nodes::Sequence.new(nil, tag, implicit, style), &block)
      end

      def mapping(target, tag, implicit, style = Nodes::Mapping::BLOCK, &block)
        collection(target, Nodes::Mapping.new(nil, tag, implicit, style), &block)
      end

      def collection(target, node)
        add(node)
        register(target, node) unless target.nil?
        outer = @into
        @into = node.children
        yield
        @into = outer
        node
      end

      def tag_for(tag, o) = o.class.name ? "#{tag}:#{o.class.name}" : tag

      def object_tag(o)
        Psych.dump_tags[o.class] || (o.class == ::Object ? "!ruby/object" : tag_for("!ruby/object", o))
      end

      def format_time(t, utc)
        t.strftime(utc ? "%Y-%m-%d %H:%M:%S.%9N Z" : "%Y-%m-%d %H:%M:%S.%9N %:z")
      end

      def dump_pairs(o)
        o.each do |k, v|
          accept(@stringify_names && k.is_a?(::Symbol) ? k.to_s : k)
          accept(v)
        end
      end

      def visit_array_subclass(o)
        tag = "!ruby/array:#{o.class}"
        ivars = o.instance_variables
        return sequence(o, tag, false) { o.each { |c| accept(c) } } if ivars.empty?
        mapping(o, tag, false) do
          accept("internal")
          sequence(nil, nil, true) { o.each { |c| accept(c) } }
          accept("ivars")
          mapping(nil, nil, true) { ivars.each { |iv| accept(iv); accept(o.instance_variable_get(iv)) } }
        end
      end

      def visit_hash_subclass(o)
        pairs = -> { o.each { |k, v| accept(k); accept(v) } }
        ivars = o.instance_variables
        return mapping(o, "!ruby/hash:#{o.class}", false, &pairs) if ivars.empty?
        mapping(o, "!ruby/hash-with-ivars:#{o.class}", false) do
          accept("ivars")
          mapping(nil, nil, true) { ivars.each { |iv| accept(iv); accept(o.instance_variable_get(iv)) } }
          accept("elements")
          mapping(nil, nil, true, &pairs)
        end
      end

      def dump_coder(o)
        c = Coder.new(object_tag(o))
        o.encode_with(c)
        case c.type
        when :scalar then scalar(c.scalar, c.tag, c.tag.nil?, false, c.style)
        when :seq then sequence(nil, c.tag, c.tag.nil?, c.style) { c.seq.each { |x| accept(x) } }
        when :map then mapping(o, c.tag, c.implicit, c.style) { c.map.each { |k, v| accept(k); accept(v) } }
        when :object then accept(c.object)
        end
      end

      def dump_ivars(target)
        target.instance_variables.each do |iv|
          scalar(iv.to_s.sub(/^@/, ""))
          accept(target.instance_variable_get(iv))
        end
      end
    end

    # Psych.safe_dump: the classes and Symbols that the caller permits.
    class RestrictedYAMLTree < YAMLTree
      PERMITTED = [::TrueClass, ::FalseClass, ::NilClass, ::Integer, ::Float, ::String, ::Array, ::Hash].freeze

      def initialize(resolver, options)
        super
        @classes = {}.compare_by_identity
        (PERMITTED + Array(options[:permitted_classes])).each { |c| @classes[c] = true }
        @symbols = Array(options[:permitted_symbols])
        @aliases = options.fetch(:aliases, false)
      end

      def accept(target)
        raise BadAlias, "Tried to dump an aliased object" if !@aliases && @node_of.key?(target)
        unless target.is_a?(::Symbol) || @classes[target.class]
          raise DisallowedClass.new("dump", target.class.name || target.class.inspect)
        end
        super
      end

      def visit_Symbol(sym)
        unless @classes[::Symbol] || @symbols.include?(sym)
          raise DisallowedClass.new("dump", "Symbol(#{sym.inspect})")
        end
        super
      end
    end
  end

  # The package's emitter over nodes: libyaml's anchors, tags and flow
  # collections, and the indentation: and line_width: of the caller.
  class SpNodeEmitter < SpEmitter
    STYLES = [nil, "plain", "'", "\"", "|", ">"].freeze

    def initialize(options)
      super(nil, options)
      @flow = 0
      @open_ended = false
    end

    def document(node)
      if @version
        put("%YAML #{@version}")
        put_break
      end
      write_indicator("---", true, false, false)
      emit(node)
      write_indent
      @out << "...\n" if @open_ended
      @out
    end

    def emit(node, in_mapping = false, simple_key = false)
      if node.alias?
        write_indicator("*#{node.anchor}", true, false, false)
        put(" ") if simple_key
        return
      end
      return emit_scalar_node(node, simple_key) if node.scalar?
      properties(node, node.tag && !node.implicit ? node.tag : nil)
      if @flow > 0 || node.style == 2 || node.children.empty?
        emit_flow(node)
      elsif node.sequence?
        emit_block_sequence(node, in_mapping)
      else
        emit_block_mapping(node)
      end
    end

    def properties(node, tag)
      write_indicator("&#{node.anchor}", true, false, false) if node.anchor
      write_indicator(tag_text(tag), true, false, false) if tag
    end

    def tag_text(tag)
      raise "tag value must not be empty" if tag.empty?
      text = ->(s) { s.gsub(/[^\w\-;\/?:@&=+$,.~*'()\[\]]/) { |c| c.bytes.map { |b| format("%%%02X", b) }.join } }
      if tag.start_with?("tag:yaml.org,2002:") && tag.length > 18
        "!!#{text.(tag[18..])}"
      elsif tag.start_with?("!") && tag.length > 1
        "!#{text.(tag[1..])}"
      else
        "!<#{text.(tag)}>"
      end
    end

    def emit_scalar_node(node, simple_key)
      value = node.value
      unless value.is_a?(::String)
        raise TypeError, "wrong argument type #{value.nil? ? "nil" : value.class} (expected String)"
      end
      tag = node.tag && !node.plain && !node.quoted ? node.tag : nil
      raise "neither tag nor implicit flags are specified" if !tag && !node.plain && !node.quoted
      a = analyze(value)
      style = STYLES[node.style] || "plain"
      style = "\"" if simple_key && a[:multiline]
      if style == "plain"
        style = "'" unless a[:block_plain] && (@flow == 0 || !flow_special?(value))
        style = "'" if value.empty? && (@flow > 0 || simple_key)
        style = "'" if !tag && !node.plain
      end
      style = "\"" if style == "'" && !a[:single]
      style = "\"" if (style == "|" || style == ">") && (!a[:block] || @flow > 0 || simple_key)
      properties(node, tag)
      write_indicator("!", true, false, false) if !tag && !node.quoted && style != "plain"
      increase_indent(true, false)
      case style
      when "plain" then write_plain(value, !simple_key)
      when "'" then write_single(value, !simple_key)
      when "\"" then write_double(value, !simple_key)
      when "|" then write_literal(value)
      else write_folded(value)
      end
      decrease_indent
    end

    # The characters that end a plain scalar inside [] or {}
    def flow_special?(value) = value.match?(/[,?\[\]{}:]|\A-(?:\s|\z)/)

    def emit_block_sequence(node, in_mapping)
      increase_indent(false, in_mapping && !@indention)
      node.children.each do |c|
        write_indent
        write_indicator("-", true, false, true)
        emit(c)
      end
      decrease_indent
    end

    def emit_block_mapping(node)
      increase_indent(false, false)
      node.children.each_slice(2) do |k, v|
        write_indent
        if simple_key_node?(k)
          emit(k, true, true)
          write_indicator(":", false, false, false)
        else
          write_indicator("?", true, false, true)
          emit(k, true)
          write_indent
          write_indicator(":", true, false, true)
        end
        emit(v, true)
      end
      decrease_indent
    end

    def emit_flow(node)
      open, close = node.sequence? ? %w([ ]) : %w({ })
      write_indicator(open, true, true, false)
      increase_indent(true, false)
      @flow += 1
      node.children.each_slice(node.sequence? ? 1 : 2).with_index do |(k, v), i|
        write_indicator(",", false, false, false) if i > 0
        write_indent if @column > @best_width
        next emit(k) unless v
        if simple_key_node?(k)
          emit(k, true, true)
          write_indicator(":", false, false, false)
        else
          write_indicator("?", true, false, false)
          emit(k, true)
          write_indent if @column > @best_width
          write_indicator(":", true, false, false)
        end
        emit(v, true)
      end
      @flow -= 1
      decrease_indent
      write_indicator(close, false, false, false)
    end

    # yaml_emitter_check_simple_key
    def simple_key_node?(node)
      length = node.anchor ? node.anchor.bytesize : 0
      return length <= 128 if node.alias?
      if node.scalar?
        return false if node.value.match?(/[\n\r\u0085\u2028\u2029]/)
        length += node.value.bytesize
        tagged = !node.plain && !node.quoted
      else
        return false unless node.children.empty?
        tagged = !node.implicit
      end
      length += tag_text(node.tag).bytesize if node.tag && tagged
      length <= 128
    end

    def block_header(indicator, chars)
      super
      @open_ended = break_char?(chars[-1]) && (chars.size == 1 || break_char?(chars[-2]))
    end
  end

  class << self
    alias sp_load_values sp_load

    def sp_load(yaml, resolver, aliases, filename, fallback, symbolize_names, freeze)
      src = sp_source(yaml)
      unless src.b.match?(/[!&*]/)
        return sp_load_values(src, resolver, aliases, filename, fallback, symbolize_names, freeze)
      end
      found, node = SpNodeParser.new(src, filename, resolver, aliases, symbolize_names).document
      return fallback unless found
      Visitors::ToRuby.new(resolver, aliases: aliases, symbolize_names: symbolize_names, freeze: freeze).accept(node)
    end

    def load_stream(yaml, filename: nil, fallback: [], symbolize_names: false, freeze: false, strict_integer: false, &block)
      resolver = SpResolver.new([], [], strict_integer, true, false, true)
      docs = sp_documents(yaml, resolver, true, filename, symbolize_names, freeze, &block)
      return docs if block
      docs.empty? ? fallback : docs
    end

    def safe_load_stream(yaml, filename: nil, permitted_classes: [], aliases: false, &block)
      docs = sp_documents(yaml, SpResolver.new(permitted_classes, [], false, true), aliases, filename, false, false)
      block ? docs.each(&block) && nil : docs
    end

    def sp_documents(yaml, resolver, aliases, filename, symbolize_names, freeze)
      parser = SpNodeParser.new(sp_source(yaml), filename, resolver, aliases, symbolize_names)
      docs = []
      while (doc = parser.next_document)[0]
        visitor = Visitors::ToRuby.new(resolver, aliases: aliases, symbolize_names: symbolize_names, freeze: freeze)
        value = visitor.accept(parser.to_node(doc[1]))
        block_given? ? yield(value) : docs << value
      end
      block_given? ? nil : docs
    end

    def dump(o, io = nil, options = {})
      sp_dump(Visitors::YAMLTree, o, io, options)
    end

    def safe_dump(o, io = nil, options = {})
      sp_dump(Visitors::RestrictedYAMLTree, o, io, options)
    end

    def sp_dump(tree, o, io, options)
      if io.is_a?(::Hash)
        options = io
        io = nil
      end
      visitor = tree.new(SpResolver.new(["Symbol"], [], false, true, true), options)
      visitor << o
      text = SpNodeEmitter.new(options).document(visitor.root)
      return text unless io
      io.write(text)
      io
    end
  end
end

class Object
  def self.yaml_tag(url)
    Psych.add_tag(url, self)
  end
end

class Set
  def encode_with(coder)
    hash = {}
    each { |m| hash[m] = true }
    coder["hash"] = hash
    coder
  end

  # (the Set comes from allocate, and the package's Set is empty only after
  # its initialize)
  def init_with(coder)
    Psych::SET_INITIALIZE.bind_call(self, coder["hash"].keys)
  end
end

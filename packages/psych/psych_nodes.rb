# Spinel bundled `psych`: Psych.parse, Psych.parse_stream, Psych::Parser and
# its Handler, TreeBuilder and Psych::Nodes, for programs that read a
# document's nodes. It is an add-on of `require "psych"`: a program that
# requires psych or yaml and names one of these gets it (the compiler's
# table of bundled parts, src/spinel_parse.c), and one that only loads or
# dumps YAML compiles psych.rb alone. ScalarScanner and ClassLoader are
# psych_scalar_scanner.rb's.
#
# Events reach the handler as the parser reads them, so an exception a
# handler raises stops the parse before it reads further. A node under an
# anchor or a tag on the line above starts at its content. Turning nodes back
# into values (Node#to_ruby) or into YAML (Node#yaml, Psych::Emitter) is not
# here.

require "psych"

module Psych
  # One node of a document as the event parser reads it, before a handler is
  # told of it: libyaml's events in the order of a walk (SpEventParser#replay).
  # kind: 0 a scalar, 1 a sequence, 2 a mapping, 3 an alias, 4 a document.
  class SpNode
    attr_accessor :kind, :value, :anchor, :tag, :plain, :quoted, :style, :implicit, :children,
                  :sl, :sc, :el, :ec, :flow, :version, :tag_directives, :implicit_end, :ml, :mc, :dm, :marks

    def initialize(kind, line, column)
      @kind = kind
      @value = ""
      @anchor = nil
      @tag = nil
      @plain = true
      @quoted = false
      @style = 1
      @implicit = true
      @children = []
      @sl = line
      @sc = column
      @el = line
      @ec = column
      @flow = false
      @version = []
      @tag_directives = []
      @implicit_end = true
      @ml = line   # (a collection's content, after its properties; a document's end event)
      @mc = column
      @dm = -1     # (a document's `---` line)
      @marks = 0   # (a collection's start event: 0 at its start, 1 over its indicator)
    end
  end

  # SpParser's grammar told to Psych::Parser's handler as libyaml's events,
  # while the parse runs: Psych.parse and Psych.parse_stream build
  # Psych::Nodes from them with a TreeBuilder. A handler's exception stops
  # the parse at the event that raised it. The grammar's Arrays and Hashes
  # stay empty here: the collection being read is the node at the top of
  # @open.
  class SpEventParser < SpParser
    def initialize(src, file, handler)
      super(src, file, SpResolver.new([], [], false, false), true, false)
      @sl = 0
      @sc = 0
      @sq = 0
      @dl = 0
      @dc = 0
      @dm = -1
      @version = []
      @tag_directives = []
      @ascii = nil
      @starts = []
      @open = []
      @handler = handler
      @pa = nil
      @pt = nil
      @pl = nil
      @pc = nil
      @defer_scalar = false
      @lb_line = nil
      @lb_ends = nil
      @pdoc = nil
    end

    def streaming_events? = true

    # Properties the grammar read for the node it is about to start: told to
    # a collection's start event or a scalar's event when the node begins.
    def node_props(anchor, tag, line = nil, column = nil)
      @pa = anchor
      @pt = tag
      @pl = line
      @pc = column
    end

    def take_props
      pa = @pa
      pt = @pt
      pl = @pl
      pc = @pc
      @pa = nil
      @pt = nil
      @pl = nil
      @pc = nil
      [pa, pt, pl, pc]
    end

    def tag_node(n, tag)
      n.tag = expand_tag(tag)
      if n.kind == 0
        # (libyaml: a scalar under the non-specific `!` is still plain_implicit)
        n.plain = tag == "!"
        n.quoted = false
      else
        n.implicit = false
      end
      n
    end

    def apply_props(n, tag_override = nil)
      pa, pt, pl, pc = take_props
      n.anchor = pa if pa
      pt = tag_override || pt
      tag_node(n, pt) if pt
      if pl && (pl < n.sl || (pl == n.sl && pc < n.sc))
        n.sl = pl
        n.sc = pc
      end
      n
    end

    # Where the document, its `---` and the scalar or alias being read
    # begin (indicator: the quote or `|` `>` of a quoted or block scalar).
    def doc_start(line, column)
      @dl = line
      @dc = column
    end

    def doc_marker_at(line)
      @dm = line
    end

    def node_start(line, column, indicator)
      @sl = line
      @sc = column
      @sq = indicator
    end

    # The document start event, before its root node's events. It is told
    # with the first node event, so a SyntaxError the scanner raises before
    # any node leaves the handler without a document event, as libyaml does.
    def document_start(implicit)
      @pdoc = [@version, @tag_directives, implicit, @dl, @dc, @dm]
    end

    def flush_document_start
      return unless @pdoc
      version, tags, implicit, dl, dc, dm = @pdoc
      @pdoc = nil
      loc(@handler, dl, dc, implicit || dm < 0 ? dl : dm, implicit || dm < 0 ? dc : 3)
      @handler.start_document(version, tags, implicit)
    end

    # The next document, or nil at the end of the stream; its end is read
    # too (a `...` line is an explicit end), and its end event told.
    def read_document
      @dm = -1
      found, doc = next_document
      return nil unless found
      skip_to_content
      doc.ml = here_line
      doc.mc = here_column
      if doc_marker? && byte == 46
        doc.implicit_end = false
        doc.el = @line
        doc.ec = 3
      else
        doc.el = here_line
        doc.ec = here_column
      end
      loc(@handler, doc.implicit_end ? doc.ml : doc.el, doc.implicit_end ? doc.mc : 0, doc.el, doc.ec)
      @handler.end_document(doc.implicit_end)
      doc
    end

    # Where the stream ends.
    def end_line = here_line
    def end_column = here_column

    # The cursor as libyaml marks it: the end of a text with no final break
    # is on the line after its last one.
    def here_line = eof? && @n > 0 && peek(@n - 1) != 10 ? @line + 1 : @line
    def here_column = eof? && @n > 0 && peek(@n - 1) != 10 ? 0 : col

    # ---- the hooks of the grammar ----

    def note_directive(text)
      if (m = text.match(/\A%YAML\s+(\d+)\.(\d+)/))
        @version = [m[1].to_i, m[2].to_i]
      elsif (m = text.match(/\A%TAG\s+(\S+)\s+(\S+)/))
        @tag_directives << [m[1], uri_decode(m[2])]
      end
      nil
    end

    def finish_document(value, explicit)
      doc = SpNode.new(4, @dl, @dc)
      doc.implicit = !explicit
      doc.version = @version
      doc.tag_directives = @tag_directives
      doc.dm = @dm if explicit
      doc.children << node_of(value)
      @version = []
      @tag_directives = []
      doc
    end

    def seq_open(flow, line, column, indentless = false)
      check_first_flow_token if flow
      n = SpNode.new(1, line, column)
      n.flow = flow
      n.style = flow ? 2 : 1
      n.marks = (flow || indentless) ? 1 : 0
      emit_collection_start(n)
      @open << n
      nil
    end

    # Scan the first token of a flow sequence before its start event, as
    # libyaml's scanner raises its errors before the parser tells of it.
    def check_first_flow_token
      si = @i
      sl = @line
      ss = @ls
      al = @sl
      ac = @sc
      aq = @sq
      flow_space
      scan_token(1) unless eof? || byte == 93
      @i = si
      @line = sl
      @ls = ss
      @sl = al
      @sc = ac
      @sq = aq
    end

    # (its start event is over its first `-`)
    def seq_indentless
      @open.last.marks = 1
      nil
    end

    def seq_push(a, v)
      @open.last.children << node_of(v)
      a
    end

    def seq_end(a)
      n = @open.pop
      n.el = here_line
      n.ec = here_column
      loc(@handler, n.el, n.flow && n.marks > 0 ? n.ec - 1 : n.ec, n.el, n.ec)
      @handler.end_sequence
      n
    end

    # (flow: nil for a pair in a flow sequence, whose marks are its key's)
    def map_open(flow, line, column)
      n = SpNode.new(2, line, column)
      n.flow = flow != false
      n.style = flow == false ? 1 : 2
      n.marks = flow ? 1 : 0
      emit_collection_start(n)
      @open << n
      nil
    end

    def map_empty?(h) = @open.last.children.empty?

    def map_end(h)
      n = @open.pop
      n.el = here_line
      n.ec = here_column
      loc(@handler, n.el, n.flow && n.marks > 0 ? n.ec - 1 : n.ec, n.el, n.ec)
      @handler.end_mapping
      n
    end

    def store(h, key, value, plain_key)
      n = @open.last
      n.children << node_of(key)
      # (an empty value is where its key's `:` line ends, mapping_value)
      if value
        n.children << value
      elsif n.flow
        n.children << node_of(nil)
      else
        n.children << empty_scalar_at(@sl, @sc)
      end
    end

    # A plain scalar's node: it ends where its text does.
    def build_plain_node(text)
      n = SpNode.new(0, @sl, @sc)
      n.value = text
      # (the cursor is past the blanks after its text)
      j = @i
      j -= 1 while j > @ls && (peek(j - 1) == 32 || peek(j - 1) == 9)
      n.el = @line
      n.ec = j - @ls
      n
    end

    def resolve_plain(text)
      n = build_plain_node(text)
      return n if @defer_scalar
      emit_scalar_node(n)
      n
    end

    # A quoted or block scalar's node, by the indicator that began it (@sq).
    def build_quoted_node(text)
      n = SpNode.new(0, @sl, @sc)
      n.value = text
      n.plain = false
      n.quoted = true
      n.style = @sq == 39 ? 2 : @sq == 34 ? 3 : @sq == 124 ? 4 : 5
      n.el = @line
      n.ec = col
      n
    end

    def quoted_scalar(text)
      n = build_quoted_node(text)
      return n if @defer_scalar
      emit_scalar_node(n)
      n
    end

    def tagged_scalar(tag, text, quoted)
      @defer_scalar = true
      n = quoted ? quoted_scalar(text) : resolve_plain(text)
      @defer_scalar = false
      n.plain = false
      n.quoted = false
      emit_scalar_node(n, tag)
      n
    end

    def alias_node(name)
      n = SpNode.new(3, @sl, @sc)
      n.anchor = name
      n.el = @line
      n.ec = col
      flush_document_start
      loc(@handler, n.sl, n.sc, n.el, n.ec)
      @handler.alias(name)
      n
    end

    def claim_anchor(v) = nil

    def empty_node(line, column, end_line, end_column)
      n = SpNode.new(0, line, column)
      n.el = end_line
      n.ec = end_column
      emit_scalar_node(n)
      n
    end

    # A node with properties starts at them.
    def mark_props(v, line, column)
      return v unless v
      if line < v.sl || (line == v.sl && column < v.sc)
        v.sl = line
        v.sc = column
      end
      v
    end

    def set_anchor(anchor, value)
      value.anchor = anchor if anchor && value
    end

    def apply_tag(tag, value)
      tag_node(node_of(value), tag)
    end

    def finish_node(value, anchor, tag)
      @early_anchor = nil
      n = node_of(value)
      n = apply_tag(tag, n) if tag
      n.anchor = anchor if anchor
      n
    end

    def finish_empty(line, column, anchor, tag)
      node_props(anchor, tag, line, column) if streaming_events?
      super
    end

    # The node a value of the grammar is: an empty one (a plain "") for none.
    def node_of(v)
      return v if v
      empty_scalar_at(@line, col)
    end

    def empty_scalar_at(line, column)
      n = SpNode.new(0, line, column)
      emit_scalar_node(n)
      n
    end

    def emit_scalar_node(n, tag_override = nil)
      apply_props(n, tag_override)
      flush_document_start
      loc(@handler, n.sl, n.sc, n.el, n.ec)
      @handler.scalar(n.value, n.anchor, n.tag, n.plain, n.quoted, n.style)
      n
    end

    def emit_collection_start(n)
      apply_props(n)
      flush_document_start
      loc(@handler, n.sl, n.sc, n.ml, n.mc + n.marks)
      if n.kind == 1
        @handler.start_sequence(n.anchor, n.tag, n.implicit, n.style)
      else
        @handler.start_mapping(n.anchor, n.tag, n.implicit, n.style)
      end
      n
    end

    # A location in characters, as libyaml counts its columns (the parser's
    # are bytes): a line's start offsets are found once, for a text that is
    # not all ASCII.
    def loc(h, l1, c1, l2, c2)
      if @ascii.nil?
        @ascii = @s.ascii_only?
        unless @ascii
          @starts = [0]
          j = 0
          while (k = @s.byteindex("\n", j))
            j = k + 1
            @starts << j
          end
        end
      end
      return h.event_location(l1, c1, l2, c2) if @ascii
      h.event_location(l1, char_col(l1, c1), l2, char_col(l2, c2))
    end

    def char_col(line, c)
      st = @starts[line]
      return c unless st
      @s.byteslice(st, c).length
    end

    # Whether a flow node at the cursor is the key of a flow-sequence pair:
    # after one node and spaces on the same line comes a `:`. Read ahead
    # without moving the parser, so the pair's mapping start event is told
    # before the key's events.
    def flow_pair_ahead?
      j = @i
      loop do
        b = peek(j)
        if b == 38  # &
          j += 1
          while (c = peek(j)) == 45 || c == 95 || (c >= 48 && c <= 57) || (c >= 65 && c <= 90) || (c >= 97 && c <= 122)
            j += 1
          end
          j += 1 while peek(j) == 32 || peek(j) == 9
        elsif b == 33  # !
          j += 1
          if peek(j) == 60  # <
            j += 1
            j += 1 while j < @n && peek(j) != 62 && peek(j) != 10 && peek(j) != 13 && peek(j) != 0
            return false unless peek(j) == 62
            j += 1
          else
            while j < @n
              c = peek(j)
              break if c == 0 || c == 32 || c == 9 || c == 10 || c == 13 || c == 44 || c == 91 || c == 93 || c == 123 || c == 125
              j += 1
            end
          end
          j += 1 while peek(j) == 32 || peek(j) == 9
        else
          break
        end
      end
      b = peek(j)
      if b == 91 || b == 123  # [ {
        k = line_bracket_ends[j]
        return false unless k
        k += 1
      elsif b == 34 || b == 39
        k = quoted_end(j)
        return false if k < 0
        k += 1
      elsif b == 42  # *
        k = j + 1
        while (c = peek(k)) == 45 || c == 95 || (c >= 48 && c <= 57) || (c >= 65 && c <= 90) || (c >= 97 && c <= 122)
          k += 1
        end
      else
        k = j
        while k < @n
          c = peek(k)
          break if c == 0 || c == 44 || c == 91 || c == 93 || c == 123 || c == 125 || c == 10 || c == 13
          if c == 58
            nc = peek(k + 1)
            if nc == 0 || nc == 32 || nc == 9 || nc == 10 || nc == 13
              break
            elsif nc == 44 || nc == 63 || nc == 91 || nc == 93 || nc == 123 || nc == 125
              return false
            end
          end
          break if c == 35 && k > j && ws_byte?(peek(k - 1))
          k += 1
        end
      end
      k += 1 while peek(k) == 32 || peek(k) == 9
      peek(k) == 58
    end

    # The matching closing bracket of each flow collection opened on the
    # current line, found in one pass.
    def line_bracket_ends
      return @lb_ends if @lb_line == @line
      ends = {}
      stack = []
      j = @ls
      while j < @n
        c = peek(j)
        break if c == 10 || c == 13
        if c == 34 || c == 39
          e = quoted_end(j)
          break if e < 0
          j = e + 1
          next
        elsif c == 35 && (j == 0 || ws_byte?(peek(j - 1)))
          break
        elsif c == 91 || c == 123
          stack << j
        elsif c == 93 || c == 125
          if (o = stack.pop)
            ends[o] = j
          end
        end
        j += 1
      end
      @lb_line = @line
      @lb_ends = ends
      ends
    end
  end

  # The receiver of a parser's events. Every event does nothing here; a
  # TreeBuilder builds the nodes of them.
  class Handler
    def start_stream(encoding) = nil
    def start_document(version, tag_directives, implicit) = nil
    def end_document(implicit) = nil
    def alias(anchor) = nil
    def scalar(value, anchor, tag, plain, quoted, style) = nil
    def start_sequence(anchor, tag, implicit, style) = nil
    def end_sequence = nil
    def start_mapping(anchor, tag, implicit, style) = nil
    def end_mapping = nil
    def empty = nil
    def end_stream = nil
    def event_location(start_line, start_column, end_line, end_column) = nil
    def streaming? = false
  end

  module Nodes
    class Node
      attr_reader :children, :tag
      attr_accessor :start_line, :start_column, :end_line, :end_column

      def initialize
        @children = []
      end

      def alias? = false
      def document? = false
      def mapping? = false
      def scalar? = false
      def sequence? = false
      def stream? = false
    end

    class Scalar < Node
      ANY = 0
      PLAIN = 1
      SINGLE_QUOTED = 2
      DOUBLE_QUOTED = 3
      LITERAL = 4
      FOLDED = 5

      attr_accessor :value, :anchor, :tag, :plain, :quoted, :style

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

      attr_accessor :anchor, :tag, :implicit, :style

      def initialize(anchor = nil, tag = nil, implicit = true, style = BLOCK)
        super()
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

      attr_accessor :anchor, :tag, :implicit, :style

      def initialize(anchor = nil, tag = nil, implicit = true, style = BLOCK)
        super()
        @anchor = anchor
        @tag = tag
        @implicit = implicit
        @style = style
      end

      def mapping? = true
    end

    class Document < Node
      attr_accessor :version, :tag_directives, :implicit, :implicit_end

      def initialize(version = [], tag_directives = [], implicit = false)
        super()
        @version = version
        @tag_directives = tag_directives
        @implicit = implicit
        @implicit_end = true
      end

      def root = children.first
      def document? = true
    end

    class Stream < Node
      ANY = 0
      UTF8 = 1
      UTF16LE = 2
      UTF16BE = 3

      attr_accessor :encoding

      def initialize(encoding = UTF8)
        super()
        @encoding = encoding
      end

      def stream? = true
    end

    class Alias < Node
      attr_accessor :anchor

      def initialize(anchor)
        @anchor = anchor
      end

      def alias? = true
    end
  end

  # Builds the Psych::Nodes tree of the events it is told: root is the
  # Stream.
  class TreeBuilder < Handler
    attr_reader :root

    def initialize
      @stack = []
      @last = nil
      @root = nil
      @start_line = nil
      @start_column = nil
      @end_line = nil
      @end_column = nil
    end

    def event_location(start_line, start_column, end_line, end_column)
      @start_line = start_line
      @start_column = start_column
      @end_line = end_line
      @end_column = end_column
    end

    def start_sequence(anchor, tag, implicit, style)
      n = Nodes::Sequence.new(anchor, tag, implicit, style)
      set_start_location(n)
      @last.children << n
      push n
    end

    def end_sequence
      n = pop
      set_end_location(n)
      n
    end

    def start_mapping(anchor, tag, implicit, style)
      n = Nodes::Mapping.new(anchor, tag, implicit, style)
      set_start_location(n)
      @last.children << n
      push n
    end

    def end_mapping
      n = pop
      set_end_location(n)
      n
    end

    def start_document(version, tag_directives, implicit)
      n = Nodes::Document.new(version, tag_directives, implicit)
      set_start_location(n)
      @last.children << n
      push n
    end

    def end_document(implicit_end = !streaming?)
      @last.implicit_end = implicit_end
      n = pop
      set_end_location(n)
      n
    end

    def start_stream(encoding)
      @root = Nodes::Stream.new(encoding)
      set_start_location(@root)
      push @root
    end

    def end_stream
      n = pop
      set_end_location(n)
      n
    end

    def scalar(value, anchor, tag, plain, quoted, style)
      s = Nodes::Scalar.new(value, anchor, tag, plain, quoted, style)
      set_location(s)
      @last.children << s
      s
    end

    def alias(anchor)
      a = Nodes::Alias.new(anchor)
      set_location(a)
      @last.children << a
      a
    end

    private

    def push(value)
      @stack.push(value)
      @last = value
    end

    def pop
      x = @stack.pop
      @last = @stack.last
      x
    end

    def set_location(node)
      set_start_location(node)
      set_end_location(node)
    end

    def set_start_location(node)
      node.start_line = @start_line
      node.start_column = @start_column
    end

    def set_end_location(node)
      node.end_line = @end_line
      node.end_column = @end_column
    end
  end

  module Handlers
    # The TreeBuilder of Psych.parse_stream with a block: each document goes
    # to the block when it ends, and the stream keeps none. (A document has no
    # location here, as in Psych.)
    class DocumentStream < TreeBuilder
      def initialize(&block)
        super()
        @block = block
      end

      def start_document(version, tag_directives, implicit)
        n = Nodes::Document.new(version, tag_directives, implicit)
        push n
      end

      def end_document(implicit_end = !streaming?)
        @last.implicit_end = implicit_end
        @block.call(pop)
      end
    end
  end

  # Reads YAML and tells its handler of each event, as libyaml's parser does.
  class Parser
    ANY = 0
    UTF8 = 1
    UTF16LE = 2
    UTF16BE = 3

    attr_accessor :handler
    attr_writer :external_encoding

    def initialize(handler = Handler.new)
      @handler = handler
      @external_encoding = ANY
    end

    def parse(yaml, path = yaml.respond_to?(:path) ? yaml.path : "<unknown>")
      sp_parse(yaml, path, false)
    end

    # (first_only: Psych.parse, which reads no further than the first document)
    def sp_parse(yaml, path, first_only)
      h = @handler
      ev = SpEventParser.new(Psych.sp_source(yaml), path, h)
      h.event_location(0, 0, 0, 0)
      h.start_stream(UTF8)
      while ev.read_document
        return self if first_only
      end
      h.event_location(ev.end_line, ev.end_column, ev.end_line, ev.end_column)
      h.end_stream
      self
    end
  end

  def self.parser = Parser.new(TreeBuilder.new)

  # The first document's node, or false when there is none.
  def self.parse(yaml, filename: nil)
    first = nil
    Parser.new(Handlers::DocumentStream.new { |d| first ||= d }).sp_parse(yaml, filename, true)
    first || false
  end

  def self.parse_file(filename, fallback: false)
    parse(File.read(filename), filename: filename) || fallback
  end

  # The stream's node; with a block, each document's node in turn instead.
  def self.parse_stream(yaml, filename: nil, &block)
    if block
      Parser.new(Handlers::DocumentStream.new(&block)).parse(yaml, filename)
    else
      parser = Parser.new(TreeBuilder.new)
      parser.parse(yaml, filename)
      parser.handler.root
    end
  end
end

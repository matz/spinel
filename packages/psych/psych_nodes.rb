# Spinel bundled `psych`: Psych.parse, Psych.parse_stream, Psych::Parser and
# its Handler, TreeBuilder and Psych::Nodes, for programs that read a
# document's nodes. It is an add-on of `require "psych"`: a program that
# requires psych or yaml and names one of these gets it (the compiler's
# table of bundled parts, src/spinel_parse.c), and one that only loads or
# dumps YAML compiles psych.rb alone. ScalarScanner and ClassLoader are
# psych_scalar_scanner.rb's.
#
# A document is read whole before its events reach the handler, and a node
# under an anchor or a tag on the line above starts at its content. Turning
# nodes back into values (Node#to_ruby) or into YAML (Node#yaml,
# Psych::Emitter) is not here.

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

  # SpParser's grammar read into nodes (SpNode) for Psych::Parser, which
  # tells its handler of each as libyaml's events: Psych.parse and
  # Psych.parse_stream build Psych::Nodes from them with a TreeBuilder.
  # A document is read whole before its events are told. The grammar's
  # Arrays and Hashes stay empty here: the collection being read is the
  # node at the top of @open.
  class SpEventParser < SpParser
    def initialize(src, file)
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

    # The next document, or nil at the end of the stream; its end is read
    # too (a `...` line is an explicit end).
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
        @tag_directives << [m[1], m[2]]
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

    def seq_open(flow, line, column)
      n = SpNode.new(1, line, column)
      n.flow = flow
      n.style = flow ? 2 : 1
      n.marks = flow ? 1 : 0
      @open << n
      nil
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
      n
    end

    # (flow: nil for a pair in a flow sequence, whose marks are its key's)
    def map_open(flow, line, column)
      n = SpNode.new(2, line, column)
      n.flow = flow != false
      n.style = flow == false ? 1 : 2
      n.marks = flow ? 1 : 0
      @open << n
      nil
    end

    def map_empty?(h) = @open.last.children.empty?

    def map_end(h)
      n = @open.pop
      n.el = here_line
      n.ec = here_column
      n
    end

    def store(h, key, value, plain_key)
      n = @open.last
      n.children << node_of(key)
      # (an empty value is where its key's `:` line ends, mapping_value)
      n.children << (value || (n.flow ? node_of(nil) : SpNode.new(0, @sl, @sc)))
    end

    # A plain scalar's node: it ends where its text does.
    def resolve_plain(text)
      n = SpNode.new(0, @sl, @sc)
      n.value = text
      # (the cursor is past the blanks after its text)
      j = @i
      j -= 1 while j > @ls && (peek(j - 1) == 32 || peek(j - 1) == 9)
      n.el = @line
      n.ec = j - @ls
      n
    end

    # A quoted or block scalar's node, by the indicator that began it (@sq).
    def quoted_scalar(text)
      n = SpNode.new(0, @sl, @sc)
      n.value = text
      n.plain = false
      n.quoted = true
      n.style = @sq == 39 ? 2 : @sq == 34 ? 3 : @sq == 124 ? 4 : 5
      n.el = @line
      n.ec = col
      n
    end

    def tagged_scalar(tag, text, quoted)
      n = quoted ? quoted_scalar(text) : resolve_plain(text)
      n.plain = false
      n.quoted = false
      n
    end

    def alias_node(name)
      n = SpNode.new(3, @sl, @sc)
      n.anchor = name
      n.el = @line
      n.ec = col
      n
    end

    def claim_anchor(v) = nil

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
      n = node_of(value)
      n.tag = full_tag(tag)
      if n.kind == 0
        # (libyaml: a scalar under the non-specific `!` is still plain_implicit)
        n.plain = tag == "!"
        n.quoted = false
      else
        n.implicit = false
      end
      n
    end

    def finish_node(value, anchor, tag)
      @early_anchor = nil
      n = node_of(value)
      n = apply_tag(tag, n) if tag
      n.anchor = anchor if anchor
      n
    end

    # A tag as libyaml resolves it: by the document's %TAG handles, then the
    # standard ones.
    def full_tag(tag)
      @tag_directives.each do |handle, prefix|
        return prefix + tag[handle.length..] if tag.start_with?(handle) && handle != "!"
      end
      expand_tag(tag)
    end

    # The node a value of the grammar is: an empty one (a plain "") for none.
    def node_of(v)
      return v if v
      SpNode.new(0, @line, col)
    end

    # ---- telling the handler ----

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

    def replay(n, h)
      case n.kind
      when 0
        loc(h, n.sl, n.sc, n.el, n.ec)
        h.scalar(n.value, n.anchor, n.tag, n.plain, n.quoted, n.style)
      when 3
        loc(h, n.sl, n.sc, n.el, n.ec)
        h.alias(n.anchor)
      when 4
        loc(h, n.sl, n.sc, n.implicit || n.dm < 0 ? n.sl : n.dm, n.implicit || n.dm < 0 ? n.sc : 3)
        h.start_document(n.version, n.tag_directives, n.implicit)
        n.children.each { |c| replay(c, h) }
        loc(h, n.implicit_end ? n.ml : n.el, n.implicit_end ? n.mc : 0, n.el, n.ec)
        h.end_document(n.implicit_end)
      else
        loc(h, n.sl, n.sc, n.ml, n.mc + n.marks)
        if n.kind == 1
          h.start_sequence(n.anchor, n.tag, n.implicit, n.style)
        else
          h.start_mapping(n.anchor, n.tag, n.implicit, n.style)
        end
        n.children.each { |c| replay(c, h) }
        loc(h, n.el, n.flow && n.marks > 0 ? n.ec - 1 : n.ec, n.el, n.ec)
        if n.kind == 1
          h.end_sequence
        else
          h.end_mapping
        end
      end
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
      ev = SpEventParser.new(Psych.sp_source(yaml), path)
      h = @handler
      h.event_location(0, 0, 0, 0)
      h.start_stream(UTF8)
      while (doc = ev.read_document)
        ev.replay(doc, h)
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

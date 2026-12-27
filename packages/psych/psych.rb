# Spinel bundled `psych` -- YAML for a Spinel program, written in Ruby.
#
# CRuby's Psych is libyaml (C) under a Ruby layer that turns its events into
# objects. This package is both halves in Ruby: a parser that reads the YAML a
# program keeps its configuration in and answers what Psych.safe_load answers,
# and an emitter that writes what Psych.dump writes. The scalar rules are
# Psych's own (Psych::ScalarScanner, copied below), and the emitter makes
# libyaml's choices of style, quoting, folding and indentation, so a document
# reads back the same and a dump is byte for byte CRuby's.
#
# What it reads: block mappings and sequences (an indentless sequence under a
# key included), flow [a, b] and {a: 1}, plain, single- and double-quoted
# scalars (folding and escapes), literal and folded block scalars with their
# chomping and indentation indicators, comments, anchors and aliases, merge
# keys (<<), explicit `? key`, `---` / `...` and the first document of a
# stream. Psych::SyntaxError, DisallowedClass, AliasesNotEnabled and
# AnchorNotDefined are raised where Psych raises them.
#
# Tags read as Psych's ToRuby reads them. A tag naming a class (!ruby/object,
# !ruby/regexp, !!set, a timestamp...) asks the class loader first, so an
# unpermitted class raises DisallowedClass as in Psych. Timestamps load as
# Time (and dates as Date when `date` is required) once permitted or under
# unsafe_load. Not here, raised as NotImplementedError where a program reaches
# them: loading a Date without `require "date"`, building another tagged
# class once permitted or under unsafe_load, an Encoding (!ruby/encoding), an
# ordered map (!!omap), dumping a value Psych would tag (a Date, Time, Range,
# a program's own object), and a collection as a mapping key in a dump.
# Psych.parse and the event and node APIs (Psych::Nodes, Psych::Handler) are
# in psych_nodes.rb, which a program that names them gets beside this file.

module Psych
  VERSION = "5.3.1"
  LIBYAML_VERSION = "0.2.5"

  class Exception < RuntimeError
  end

  class BadAlias < Exception
  end

  class AliasesNotEnabled < BadAlias
    def initialize
      super "Alias parsing was not enabled. To enable it, pass `aliases: true` to `Psych::load` or `Psych::safe_load`."
    end
  end

  class AnchorNotDefined < BadAlias
    def initialize(anchor_name)
      super "An alias referenced an unknown anchor: #{anchor_name}"
    end
  end

  class DisallowedClass < Exception
    def initialize(action, klass_name)
      super "Tried to #{action} unspecified class: #{klass_name}"
    end
  end

  class SyntaxError < Exception
    attr_reader :file, :line, :column, :offset, :problem, :context

    def initialize(file, line, col, offset, problem, context)
      err = context ? "#{problem} #{context}" : problem
      super("(#{file || '<unknown>'}): #{err} at line #{line} column #{col}")
      @file = file
      @line = line
      @column = col
      @offset = offset
      @problem = problem
      @context = context
    end
  end

  # Psych::ScalarScanner's patterns, verbatim but for the /x layout.
  TIME_RE = /^-?\d{4}-\d{1,2}-\d{1,2}(?:[Tt]|\s+)\d{1,2}:\d\d:\d\d(?:\.\d*)?(?:\s*(?:Z|[-+]\d{1,2}:?(?:\d\d)?))?$/
  FLOAT_RE = /^(?:[-+]?([0-9][0-9_,]*)?\.[0-9]*([eE][-+][0-9]+)?)$/
  INTEGER_STRICT_RE = /^(?:[-+]?0b[_]*[0-1][0-1_]*|[-+]?0[_]*[0-7][0-7_]*|[-+]?(0|[1-9][0-9_]*)|[-+]?0x[_]*[0-9a-fA-F][0-9a-fA-F_]*)$/
  INTEGER_LEGACY_RE = /^(?:[-+]?0b[_,]*[0-1][0-1_,]*|[-+]?0[_,]*[0-7][0-7_,]*|[-+]?(?:0|[1-9](?:[0-9]|,[0-9]|_[0-9])*)|[-+]?0x[_,]*[0-9a-fA-F][0-9a-fA-F_,]*)$/
  STRINGISH_RE = %r{^[^\d.:-]?[[:alpha:]_\s!@#$%\^&*(){}<>|/\\~;=]+}
  DATE_RE = /^\d{4}-(?:1[012]|0\d|\d)-(?:[12]\d|3[01]|0\d|\d)$/
  SEXAGESIMAL_INT_RE = /^[-+]?[0-9][0-9_]*(:[0-5]?[0-9]){1,2}$/
  SEXAGESIMAL_FLOAT_RE = /^[-+]?[0-9][0-9_]*(:[0-5]?[0-9]){1,2}\.[0-9_]*$/

  # Which classes and symbols a load may build (Psych::ClassLoader::Restricted)
  # and how its plain scalars resolve (Psych::ScalarScanner#tokenize).
  class SpResolver
    def initialize(permitted_classes, permitted_symbols, strict_integer, parse_symbols, for_dump = false, unsafe = false)
      @classes = permitted_classes.map { |c| c.to_s }
      # Psych.unsafe_load: no restriction (Psych::ClassLoader, not ::Restricted)
      @unsafe = unsafe
      @symbols = permitted_symbols.map { |s| s.to_s }
      @strict_integer = strict_integer
      @parse_symbols = parse_symbols
      # Psych's dump scans with an unrestricted class loader: a date or a
      # time is not a String there, whatever a load permits
      @for_dump = for_dump
    end

    def permits?(name)
      @unsafe || @classes.include?(name)
    end

    def symbolize(name)
      unless @unsafe
        raise DisallowedClass.new("load", "Symbol") unless @classes.include?("Symbol")
        raise DisallowedClass.new("load", "Symbol") unless @symbols.empty? || @symbols.include?(name)
      end
      name.to_sym
    end

    # A node that Psych builds as an object of the class `name` (a Regexp, a
    # Struct, a program's own class): the class loader's answer for a class
    # the load does not permit, and NotImplementedError for one it does,
    # since this package builds only Strings, numbers, Symbols, true, false,
    # nil, Time, Date (when `date` is required), Arrays and Hashes.
    def build_class(name)
      raise DisallowedClass.new("load", name) unless permits?(name)
      raise NotImplementedError, "loading a #{name} from YAML is not supported in Spinel's psych"
    end

    # Psych::ScalarScanner#parse_time: UTC for 'Z', local at the same epoch
    # when no offset is written, or Time.new with the parsed UTC offset.
    def parse_time(string)
      date, time = string.split(/[Tt]|\s+/, 2)
      yy, m, dd = date.match(/^(-?\d{4})-(\d{1,2})-(\d{1,2})/).captures.map { |x| x.to_i }
      md = time.match(/(\d+:\d+:\d+)(?:\.(\d*))?\s*(Z|[-+]\d+(:\d\d)?)?/)
      hh, mm, ss = md[1].split(":").map { |x| x.to_i }
      return string if hh == 24 && (mm != 0 || ss != 0)
      fstr = md[2]
      nsec = fstr && !fstr.empty? ? fstr[0, 9].ljust(9, "0").to_i : 0

      zone = md[3]
      if zone == "Z" || !zone
        t = Time.utc(yy, m, dd, hh, mm, ss)
        t = t + Rational(nsec, 1_000_000_000) if nsec > 0
        return zone ? t : t.getlocal
      end

      tz = zone.match(/^([+\-]?\d{1,2}):?(\d{1,2})?$/).captures.compact.map { |digit| Integer(digit, 10) }
      offset = tz[0] * 3600
      if offset < 0
        offset -= (tz[1] || 0) * 60
      else
        offset += (tz[1] || 0) * 60
      end

      t = Time.new(yy, m, dd, hh, mm, ss, offset)
      nsec > 0 ? t + Rational(nsec, 1_000_000_000) : t
    rescue ArgumentError
      string
    end

    def parse_date(string)
      if defined?(Date) && defined?(Date::GREGORIAN)
        Date.strptime(string, "%F", Date::GREGORIAN)
      else
        raise NotImplementedError, 'YAML dates (Date) require `require "date"` in Spinel\'s psych'
      end
    rescue ArgumentError
      string
    end

    def tokenize(string)
      return nil if string.empty?
      if string.match?(STRINGISH_RE) || string.include?("\n")
        return string if string.length > 5
        if string.match?(/^[^ytonf~]/i)
          string
        elsif string == "~" || string.match?(/^null$/i)
          nil
        elsif string.match?(/^(yes|true|on)$/i)
          true
        elsif string.match?(/^(no|false|off)$/i)
          false
        else
          string
        end
      # Both integer patterns accept plain decimal digits. Leave leading
      # zeroes to the octal rule and larger values to Integer.
      elsif string.match?(/\A(?:0|[1-9][0-9]{0,17})\z/)
        string.to_i
      elsif string.match?(TIME_RE)
        return :sp_time if @for_dump
        raise DisallowedClass.new("load", "Time") unless permits?("Time")
        parse_time(string)
      elsif string.match?(DATE_RE)
        return :sp_date if @for_dump
        raise DisallowedClass.new("load", "Date") unless permits?("Date")
        parse_date(string)
      elsif string.match?(/^\+?\.inf$/i)
        Float::INFINITY
      elsif string.match?(/^-\.inf$/i)
        -Float::INFINITY
      elsif string.match?(/^\.nan$/i)
        Float::NAN
      elsif @parse_symbols && string.match?(/^:./)
        if string =~ /^:(["'])(.*)\1/
          symbolize($2.sub(/^:/, ""))
        else
          symbolize(string.sub(/^:/, ""))
        end
      elsif string.match?(SEXAGESIMAL_INT_RE)
        i = 0
        parts = string.split(":")
        parts.each_with_index { |n, e| i += n.to_i * 60**(e - 2).abs }
        i
      elsif string.match?(SEXAGESIMAL_FLOAT_RE)
        f = 0.0
        parts = string.split(":")
        parts.each_with_index { |n, e| f += n.to_f * 60**(e - 2).abs }
        f
      elsif string.match?(FLOAT_RE)
        if string.match?(/\A[-+]?\.\Z/)
          string
        else
          Float(string.delete(",_").gsub(/\.([Ee]|$)/, '\1'))
        end
      elsif string.match?(@strict_integer ? INTEGER_STRICT_RE : INTEGER_LEGACY_RE)
        Integer(string.delete(",_"))
      else
        string
      end
    end
  end

  # One document, read straight into Ruby values. The scanner works on bytes;
  # `@ls` is the offset where the current line starts, so a column is
  # `@i - @ls`, and lines are counted for Psych::SyntaxError's position.
  # The grammar calls hooks where a node begins and ends (seq_open,
  # seq_push, seq_end, map_open, store, map_end, resolve_plain, quoted_scalar,
  # alias_node, finish_node, finish_document, and node_start and the others
  # that say where a node is): a load builds its values in them, and a
  # subclass may answer them its own way. A collection is built here as an
  # Array or a Hash whatever the hooks answer, so the load's types do not
  # depend on them.
  class SpParser
    # What libyaml's reader refuses anywhere in a document.
    CONTROL_RE = /[\u0000-\u0008\u000b\u000c\u000e-\u001f\u007f-\u0084\u0086-\u009f\ufffe\uffff]/

    # libyaml's reader validates the input one 16384-byte read at a time:
    # bytes past that window are checked when the parser reaches them.
    READ_AHEAD = 16384

    # libyaml's reader accepts only UTF-8 input (a binary string included),
    # before the scanner runs: the first malformed sequence is a SyntaxError
    # at the reader's mark (line 1, column 1) carrying the byte's offset.
    # Validate from `start` through `target`; a sequence beginning before
    # `target` is checked whole even if it ends past the window.
    def check_utf8_from(start, target)
      n = @raw_n
      i = start
      while i < target
        b = @raw.getbyte(i)
        if b < 0x80
          i += 1
          next
        end
        if b < 0xC0
          utf8_error(i, "invalid leading UTF-8 octet")
        elsif b < 0xE0
          width = 2
          min = 0x80
          value = b & 0x1F
        elsif b < 0xF0
          width = 3
          min = 0x800
          value = b & 0x0F
        elsif b < 0xF8
          width = 4
          min = 0x10000
          value = b & 0x07
        else
          utf8_error(i, "invalid leading UTF-8 octet")
        end
        j = i + 1
        k = 1
        while k < width
          if j >= n
            utf8_error(i, "incomplete UTF-8 octet sequence")
          end
          c = @raw.getbyte(j)
          if c < 0x80 || c > 0xBF
            utf8_error(j, "invalid trailing UTF-8 octet")
          end
          value = (value << 6) | (c & 0x3F)
          j += 1
          k += 1
        end
        if value < min
          utf8_error(i, "invalid length of a UTF-8 sequence")
        end
        if (value >= 0xD800 && value <= 0xDFFF) || value > 0x10FFFF
          utf8_error(i, "invalid Unicode character")
        end
        i = j
      end
      i
    end

    def utf8_error(offset, problem)
      raise SyntaxError.new(@file, 1, 1, offset, problem, nil)
    end

    # The normalized offset of the raw byte boundary `r`, or @n at the end.
    # With no unusual line breaks the source maps byte for byte (past BOM).
    def norm_offset_at_raw(r)
      return @n if r >= @raw_n
      if @chunk_norm_ends.nil?
        v = r - @bom
        return v < 0 ? 0 : (v > @n ? @n : v)
      end
      v = @chunk_norm_ends[r / READ_AHEAD]
      v.nil? ? @n : v
    end

    # Extend reader validation to the next window once the parser reaches
    # the end of what the reader has already consumed.
    def ensure_valid(pos)
      while pos >= @norm_valid_limit && @raw_checked < @raw_n
        @raw_chunk_end += READ_AHEAD
        target = @raw_chunk_end < @raw_n ? @raw_chunk_end : @raw_n
        @raw_checked = check_utf8_from(@raw_checked, target)
        @norm_valid_limit = target >= @raw_n ? @n : norm_offset_at_raw(target)
      end
    end

    # The line breaks, as libyaml's YAML 1.1 reading has them: CR LF, CR,
    # LF and U+0085 are one newline each, and U+2028 and U+2029 are breaks
    # too, kept as themselves where a newline would be folded or copied.
    # The reader tests one byte for a break, so the source is rewritten:
    # every newline is a LF, and a CR stands for a U+2028 or a U+2029, which
    # @kept names by the CR's byte offset (break_text).
    def normalize_breaks(src)
      unless src.include?("\r") || src.include?("\u0085") || src.include?("\u2028") || src.include?("\u2029")
        return src
      end
      n = src.bytesize
      out = +""
      kept = nil
      ends = []
      i = 0
      next_b = READ_AHEAD
      while i < n
        b = src.getbyte(i)
        tok_len = 0
        tok_out = nil
        tok_kept = nil
        if b == 13
          tok_len = i + 1 < n && src.getbyte(i + 1) == 10 ? 2 : 1
          tok_out = "\n"
        elsif b == 10
          tok_len = 1
          tok_out = "\n"
        elsif b == 0xC2 && i + 1 < n && src.getbyte(i + 1) == 0x85
          tok_len = 2
          tok_out = "\n"
        elsif b == 0xE2 && i + 2 < n && src.getbyte(i + 1) == 0x80 && (src.getbyte(i + 2) == 0xA8 || src.getbyte(i + 2) == 0xA9)
          tok_len = 3
          tok_out = "\r"
          tok_kept = src.byteslice(i, 3)
        end
        if tok_len == 0
          start = i
          i += 1
          while i < n
            c = src.getbyte(i)
            break if c == 13 || c == 10 ||
                     (c == 0xC2 && i + 1 < n && src.getbyte(i + 1) == 0x85) ||
                     (c == 0xE2 && i + 2 < n && src.getbyte(i + 1) == 0x80 && (src.getbyte(i + 2) == 0xA8 || src.getbyte(i + 2) == 0xA9))
            i += 1
          end
          seg_start = @bom + start
          seg_end = @bom + i
          while next_b < @raw_n && next_b <= seg_end
            ends[next_b / READ_AHEAD] = out.bytesize + (next_b - seg_start) if next_b >= seg_start
            next_b += READ_AHEAD
          end
          out << src.byteslice(start, i - start)
        else
          raw_start = @bom + i
          raw_end = raw_start + tok_len
          if tok_kept
            kept = {} if kept.nil?
            kept[out.bytesize] = tok_kept
          end
          out << tok_out
          while next_b < @raw_n && next_b <= raw_end
            ends[next_b / READ_AHEAD] = out.bytesize if next_b > raw_start
            next_b += READ_AHEAD
          end
          i += tok_len
        end
      end
      @kept = kept
      @chunk_norm_ends = ends
      out
    end

    # The text of the break at the cursor: a newline, or the U+2028 or
    # U+2029 a CR stands for.
    def break_text
      return "\n" unless byte == 13
      k = @kept
      t = k.nil? ? nil : k[@i]
      t.nil? ? "\n" : t
    end

    # What a run of breaks inside a flow scalar becomes: a lone newline
    # folds to a space, more newlines keep all but the first, and a first
    # break that is U+2028 or U+2029 is kept with the rest.
    def fold_breaks(lead, trail)
      return lead + trail unless lead == "\n"
      trail.empty? ? " " : trail
    end

    # ---- the cursor ----

    def byte(o = 0)
      peek(@i + o)
    end

    def peek(j)
      return 0 if j < 0 || j >= @n
      ensure_valid(j) if j >= @norm_valid_limit
      @s.getbyte(j)
    end

    def slice_at(off, len)
      return @s.byteslice(off, len) if len <= 0
      last = off + len - 1
      last = @n - 1 if last >= @n
      ensure_valid(last) if last >= 0 && last >= @norm_valid_limit
      @s.byteslice(off, len)
    end

    def col
      @i - @ls
    end

    def eof?
      @i >= @n
    end

    def blank_at?(o)
      b = byte(o)
      b == 32 || b == 9 || b == 10 || b == 13 || b == 0
    end

    def eol?
      b = byte
      b == 10 || b == 13 || b == 0 || (b == 35 && (@i == 0 || ws_byte?(peek(@i - 1))))
    end

    def ws_byte?(b)
      b == 32 || b == 9 || b == 10 || b == 13
    end

    def newline
      @i += 1  # one break: one byte, after normalize_breaks
      @ls = @i
      @line += 1
    end

    def skip_space
      @i += 1 while byte == 32 || byte == 9
    end

    def skip_comment
      @i += 1 while !eof? && byte != 10 && byte != 13 if byte == 35
    end

    # Spaces, comments and line breaks up to the next content (or the end).
    def skip_to_content
      loop do
        if @i == @ls
          # a line's indentation is spaces: libyaml skips a tab only after
          # the line's first token, so one here cannot start anything
          @i += 1 while byte == 32
          if byte == 9
            error("found character that cannot start any token", "while scanning for the next token")
          end
        else
          skip_space
        end
        skip_comment
        if byte == 10 || byte == 13
          newline
        else
          return
        end
      end
    end

    def error(problem, context = nil, line = @line, column = col)
      raise SyntaxError.new(@file, line + 1, column + 1, 0, problem, context)
    end

    # The spaces after a `-`, `?` or `:` that may start a block collection:
    # a tab there cannot be indentation, so no token starts at it.
    def indicator_space
      @i += 1 while byte == 32
      return unless byte == 9
      error("found character that cannot start any token", "while scanning for the next token")
    end

    # Refuses the indicators no plain scalar starts with.
    def check_plain_start(flow)
      b = byte
      if b == 64 || b == 96 || b == 37 || (flow && (b == 124 || b == 62))  # @ ` % | >
        error("found character that cannot start any token", "while scanning for the next token")
      end
      if !flow && (b == 44 || b == 93 || b == 125)  # , ] }
        error("did not find expected node content", "while parsing a block node")
      end
    end

    # The name after the `&` or `*` at the cursor, which it moves past.
    def anchor_name(what)
      start = @i
      start_col = col
      @i += 1
      while (b = byte) == 45 || b == 95 || (b >= 48 && b <= 57) || (b >= 65 && b <= 90) || (b >= 97 && b <= 122)
        @i += 1
      end
      b = byte
      if @i == start + 1 || !(blank_at?(0) || b == 58 || b == 63 || b == 44 || b == 93 || b == 125 || b == 37 || b == 64 || b == 96)
        error("did not find expected alphabetic or numeric character", "while scanning #{what}", @line, start_col)
      end
      slice_at(start + 1, @i - start - 1)
    end

    def doc_marker?
      return false unless col == 0
      three = slice_at(@i, 3)
      (three == "---" || three == "...") && blank_at?(3)
    end

    def seq_entry?
      byte == 45 && blank_at?(1)
    end

    # ---- the document ----

    def parse_stream
      skip_to_content
      doc_start(@line, col)
      @tag_handles = {}
      directives = false
      while byte == 37 && col == 0  # %YAML / %TAG directives
        start = @i
        @i += 1 until eof? || byte == 10 || byte == 13
        directive = slice_at(start, @i - start)
        check_directive(directive)
        declare_tag_handle(directive) if directive.start_with?("%TAG")
        note_directive(directive)
        directives = true
        skip_to_content
      end
      if col == 0 && slice_at(@i, 3) == "---" && blank_at?(3)
        doc_marker_at(@line)
        @i += 3
        skip_space
        document_start(false)
        if eol?
          skip_to_content
          value = (eof? || doc_marker?) ? nil : parse_block_node(-1)
        else
          value = parse_inline_value(-1)
        end
        return [true, finish_document(value, true)]
      end
      error("did not find expected <document start>", nil, 0, 0) if directives
      return [false, nil] if eof?
      error("did not find expected node content", "while parsing a block node") if doc_marker?
      document_start(true)
      [true, finish_document(parse_block_node(-1), false)]
    end

    def check_directive(text)
      return check_tag_directive(text) if text.match?(/\A%TAG\s/)
      unless text.match?(/\A%YAML\s/)
        error("found unknown directive name", "while scanning a directive", @line, 0)
      end
      error("found incompatible YAML document", nil, 0, 0) unless text.match?(/\A%YAML\s+1\.[12]\s*(#.*)?\z/)
    end

    # `%TAG handle prefix`: one declaration of a handle in a document.
    def declare_tag_handle(text)
      _, handle, prefix = text.split
      error("found duplicate %TAG directive", nil, 0, 0) if @tag_handles.key?(handle)
      @tag_handles[handle] = prefix
    end

    # A %TAG line's form, and the escapes of its prefix, which is a URI of
    # its own: a suffix cannot complete one.
    def check_tag_directive(text)
      unless text =~ %r{\A%TAG[ \t]+!(?:[-\w]*!)?[ \t]+([-\w;/?:@&=+$,.!~*'()\[\]%]+)(?:[ \t]+(?:#.*)?)?\z}
        error("did not find expected whitespace or line break", "while scanning a %TAG directive", @line, 0)
      end
      prefix = $1
      check_tag_escapes(prefix, 0, "while parsing a %TAG directive") if prefix.include?("%")
    end

    # The next document of a stream, or [false, nil] at its end: the `...`
    # lines after the last one are passed first. Only the first document may
    # leave its `---` out; anything else there is libyaml's error, which
    # carries no position.
    def next_document
      if @doc_count == 0
        @doc_count = 1
        return parse_stream
      end
      skip_to_content
      while doc_marker? && byte == 46
        @i += 3
        skip_to_content
      end
      return [false, nil] if eof?
      unless byte == 37 || doc_marker?
        raise SyntaxError.new(@file, 1, 1, 0, "did not find expected <document start>", nil)
      end
      @anchors = {}
      parse_stream
    end

    # ---- block nodes ----

    # The node starting at the cursor (its first content), inside a parent at
    # column `parent`. A node at or left of that column is empty.
    # `indentless`: as in block_node_or_nil, for a node after properties.
    def parse_block_node(parent, indentless = false)
      return nil if eof? || doc_marker?
      c = col
      return nil if c <= parent
      b = byte
      if b == 38 || b == 33  # & anchor, ! tag
        return parse_properties(parent, true, indentless)
      end
      return parse_alias if b == 42 && !mapping_key_here?
      return parse_block_sequence(c) if seq_entry?
      return parse_block_mapping(c) if mapping_key_here?
      parse_scalar_or_flow(parent, false)
    end

    # The value written on a key's or an entry's own line.
    def parse_inline_value(parent)
      b = byte
      return parse_properties(parent, false) if b == 38 || b == 33
      return parse_alias if b == 42
      error("block sequence entries are not allowed in this context") if seq_entry?
      error("mapping keys are not allowed in this context") if b == 63 && blank_at?(1)
      parse_scalar_or_flow(parent, true)
    end

    def parse_scalar_or_flow(parent, inline)
      b = byte
      if b == 91 || b == 123  # [ {
        start_line = @line
        start_col = col
        # an anchor on the line above is the mapping's, when this is its first key
        return parse_block_mapping(start_col) if !inline && streaming_events? && flow_key_here?
        return parse_block_mapping(start_col) if !inline && @early_anchor && flow_key_here?
        v = parse_flow_node(0)
        skip_space
        # a collection that is a mapping's first key (`[a]: 1`)
        return parse_block_mapping(start_col, true, v) if !inline && @line == start_line && byte == 58 && blank_at?(1)
        expect_line_end
        return v
      end
      if b == 124 || b == 62  # | >
        return quoted_scalar(parse_block_scalar(parent))
      end
      if b == 34 || b == 39
        v = quoted_scalar(parse_quoted(parent))
        if byte == 58 && blank_at?(1)
          error("mapping values are not allowed in this context") if inline
        end
        expect_line_end
        return v
      end
      text = parse_plain(parent, inline)
      resolve_plain(text)
    end

    def expect_line_end
      skip_space
      if byte == 58 && blank_at?(1)
        error("mapping values are not allowed in this context")
      end
      # (anything else on the line is the enclosing collection's error)
    end

    # `outer_anchor`, `outer_tag`: properties on a line above, which are the
    # node's too, or those of the mapping when this line has its first key.
    def parse_properties(parent, block, indentless = !block, outer_anchor = nil, outer_tag = nil, node_line = @line, node_col = col)
      pstart = @i
      pcol = col
      anchor = nil
      tag = nil
      node_tag = outer_tag
      node_anchor = outer_anchor
      while byte == 38 || byte == 33
        # one node has one anchor and one tag
        if byte == 38 ? anchor : tag
          block ? scan_key_line(pstart) : check_property(false)
          check_handle(node_tag, node_line, node_col) if node_tag
          # (in a collection the rest is an error, ahead of the tag's)
          return finish_empty(node_line, node_col, node_anchor, parent < 0 ? node_tag : nil)
        end
        if byte == 38
          anchor = anchor_name("an anchor")
          # an anchor after a second tag belongs to the next node,
          node_anchor ||= anchor unless outer_tag && tag
        else
          tag = scan_tag(false)
          # as a tag after a second anchor does.
          node_tag ||= tag unless outer_anchor && anchor
        end
        property_end unless (anchor && outer_anchor) || (tag && outer_tag)
        skip_space
      end
      if ((anchor && outer_anchor) || (tag && outer_tag)) && (eol? || !(mapping_key_here? || flow_key_here?))
        scan_key_line(pstart)
        @i = pstart
        check_handle(node_tag, node_line, node_col) if node_tag
        return finish_empty(node_line, node_col, node_anchor, parent < 0 ? node_tag : nil)
      end
      error("block sequence entries are not allowed in this context") if seq_entry?
      check_after_property(parent) if !eol? && (outer_anchor || outer_tag || byte == 42)
      if outer_anchor || outer_tag
        if !eol? && (mapping_key_here? || flow_key_here?)
          @i = pstart
          @early_anchor = same_collection_tag?(outer_tag) ? outer_anchor : nil
          node_props(outer_anchor, outer_tag) if streaming_events?
          return finish_node(parse_block_mapping(pcol), outer_anchor, outer_tag)
        end
        anchor ||= outer_anchor
        tag ||= outer_tag
      end
      check_handle(tag, node_line, node_col) if tag
      return alias_after_property(parent, anchor, tag, node_line, node_col) if byte == 42
      # an untagged collection is its anchor's from the start, so an alias
      # inside it (`&1 [a, *1]`) is the collection itself, as in Psych
      @early_anchor = same_collection_tag?(tag) ? anchor : nil
      value =
        if eol?
          skip_to_content
          if (byte == 38 || byte == 33) && !doc_marker? && col > parent
            return parse_properties(parent, true, indentless, anchor, tag, node_line, node_col)
          end
          return alias_after_property(parent, anchor, tag, node_line, node_col) if byte == 42 && parent < 0 && !mapping_key_here?
          if tag && col > parent && !eof? && !doc_marker? && !seq_entry? && !mapping_key_here?
            error("did not find expected key", "while parsing a block mapping") if byte == 42
            node_props(anchor, tag, node_line, node_col) if streaming_events? && (anchor || tag)
            parse_tagged(tag, parent, false)   # (a scalar is read by its tag)
          else
            node_props(anchor, tag, node_line, node_col) if streaming_events? && (anchor || tag)
            block_node_or_nil(parent, indentless)
          end
        elsif block
          if mapping_key_here?
            # properties on the line of an implicit key are the key's own
            # (`&a key: v`, `! '': v`): the mapping starts at them
            @i = pstart
            @early_anchor = nil
            return parse_block_mapping(pcol)
          elsif byte == 91 || byte == 123
            # so are those of a collection that is a key (`&a [1]: v`)
            if streaming_events? && flow_key_here?
              @i = pstart
              @early_anchor = nil
              return parse_block_mapping(pcol)
            end
            node_props(anchor, tag, node_line, node_col) if streaming_events? && (anchor || tag)
            line = @line
            v = parse_flow_node(0)
            skip_space
            return parse_block_mapping(pcol, true, finish_node(v, anchor, tag)) if @line == line && byte == 58 && blank_at?(1)
            expect_line_end
            v
          else
            node_props(anchor, tag, node_line, node_col) if streaming_events? && (anchor || tag)
            parse_tagged(tag, parent, false)
          end
        else
          node_props(anchor, tag, node_line, node_col) if streaming_events? && (anchor || tag)
          parse_tagged(tag, parent, true)
        end
      mark_props(finish_node(value, anchor, tag), node_line, node_col)
    end

    # The errors of what follows a second anchor or tag. The first property,
    # at `first`, can begin an implicit key, so libyaml reads the tokens of
    # its line, up to a `:` that makes it one, or up to the first token after
    # the line.
    def scan_key_line(first, mapping_line = -1, mapping_col = 0)
      start = @i
      line = @line
      ls = @ls
      depth = 0
      counted = first
      chars = 0
      while @line == line
        # The simple key limit counts characters, but the cursor counts bytes.
        if @i - first > 1024
          break if @i - first > 4096
          chars += slice_at(counted, @i - counted).length
          break if chars > 1024
          counted = @i
        end
        if eol? || byte == 35
          break if mapping_line >= 0
          skip_to_content
          # (an entry or a key can begin there)
          scan_token(depth) unless eof? || doc_marker? || ((byte == 45 || byte == 63) && blank_at?(1))
          break
        end
        if byte == 32 || byte == 9
          skip_space
        elsif byte == 58 && depth == 0 && blank_at?(1)
          if mapping_line >= 0
            error("did not find expected key", "while parsing a block mapping", mapping_line, mapping_col)
          end
          error("did not find expected key", "while parsing a block mapping", line, first - ls)
        elsif depth == 0 && (byte == 44 || byte == 93 || byte == 125)
          break   # (libyaml gives up the key at a `,`, `]` or `}`)
        else
          depth = scan_token(depth)
        end
      end
      if mapping_line >= 0
        error("could not find expected ':'", "while scanning a simple key", line, first - ls)
      end
      @i = start
      @line = line
      @ls = ls
    end

    # Moves past the token at the cursor and answers the depth of flow
    # collections after it. A plain scalar takes the line break after it.
    def scan_token(depth)
      case byte
      when 38 then anchor_name("an anchor")
      when 42 then anchor_name("an alias")
      when 33 then scan_tag(depth > 0)
      when 34, 39 then parse_quoted(-1)
      when 91, 123
        @i += 1
        return depth + 1
      when 93, 125
        @i += 1
        return depth > 0 ? depth - 1 : 0
      when 44 then @i += 1
      else
        scan_plain_or_indicator(depth)
      end
      depth
    end

    def scan_plain_or_indicator(depth)
      b = byte
      if depth == 0 && (b == 124 || b == 62)
        parse_block_scalar(-1)
        return
      end
      if b == 37 && col == 0
        start = @i
        @i += 1 until eof? || byte == 10 || byte == 13
        check_directive(slice_at(start, @i - start))
        return
      end
      check_plain_start(true)
      if (b == 45 || b == 63) && blank_at?(1)
        error(b == 45 ? "block sequence entries are not allowed in this context" : "mapping keys are not allowed in this context") if depth == 0
        @i += 1
        return
      end
      if b == 58 && depth > 0
        @i += 1
        return
      end
      if depth > 0
        flow_scalar_text
        return
      end
      until eof? || eol?
        break if byte == 58 && blank_at?(1)
        @i += 1
      end
      newline if byte == 10 || byte == 13
    end

    def scan_tag(flow)
      start = @i
      verbatim = byte(1) == 60
      if verbatim
        @i += 2
        @i += 1 until blank_at?(0) || byte == 62
        uri = slice_at(start + 2, @i - start - 2)
        invalid = uri =~ %r{[^-\w;/?:@&=+$.!~*'()%,\[\]]}
        if uri.empty? || invalid == 0
          error("did not find expected tag URI", "while parsing a tag", @line, start - @ls)
        end
        if invalid || byte != 62
          error("did not find the expected '>'", "while scanning a tag", @line, start - @ls)
        end
        @i += 1
      else
        @i += 1 until blank_at?(0) || flow_end_byte?(byte)
      end
      tag = slice_at(start, @i - start)
      if tag.match?(/\A![-\w]*!\z/)
        error("did not find expected tag URI", "while parsing a tag", @line, start - @ls)
      end
      check_tag_escapes(tag, start - @ls) if tag.include?("%")
      if (blank_at?(0) || (flow && byte == 44)) && (verbatim || tag.match?(%r{\A![-\w;/?:@&=+$.!~*'()%]*\z}))
        return tag
      end
      error("did not find expected whitespace or line break", "while scanning a tag", @line, start - @ls)
    end

    # libyaml looks at an octet's lead and continuation bits alone: an
    # overlong form, a surrogate and a value above U+10FFFF pass, and the
    # load that reads the tag refuses them (apply_tag).
    def check_tag_escapes(tag, column, context = "while parsing a tag")
      i = 0
      remaining = 0
      while i < tag.bytesize
        if tag.getbyte(i) != 37 && remaining == 0
          i += 1
          next
        end
        escape = tag.byteslice(i, 3)
        unless escape.match?(/\A%[0-9a-fA-F]{2}\z/)
          error("did not find URI escaped octet", context, @line, column)
        end
        b = escape[1, 2].hex
        if remaining > 0
          if b < 0x80 || b > 0xBF
            error("found an incorrect trailing UTF-8 octet", context, @line, column)
          end
          remaining -= 1
        elsif b >= 0x80
          if b < 0xC0 || b >= 0xF8
            error("found an incorrect leading UTF-8 octet", context, @line, column)
          end
          remaining = b < 0xE0 ? 1 : (b < 0xF0 ? 2 : 3)
        end
        i += 3
      end
      error("did not find URI escaped octet", context, @line, column) if remaining > 0
    end

    def check_handle(tag, line, column)
      if tag =~ /\A(![-\w]+!)/ && !@tag_handles.key?($1)
        error("found undefined tag handle", "while parsing a node", line, column)
      end
    end

    def flow_end_byte?(b)
      b == 44 || b == 91 || b == 93 || b == 123 || b == 125
    end

    # Does the tag leave the collection it is on as it is (none, !!seq or
    # !!map)? Then the collection is the node's value from the start.
    def same_collection_tag?(tag)
      @early_sequence = false
      return true if tag.nil?
      t = expand_tag(tag)
      return true if t == "tag:yaml.org,2002:seq" || t == "tag:yaml.org,2002:map"
      # (a tag of a scalar does nothing to a sequence)
      @early_sequence = %w[str int float bool null].any? { |name| t == "tag:yaml.org,2002:#{name}" }
    end

    # An alias after properties remains unread for the next document.
    def alias_after_property(parent, anchor, tag, line, column)
      error("did not find expected node content", "while parsing a block node") unless parent < 0
      check_property(false)
      finish_empty(line, column, anchor, tag)
    end

    def property_end
      @property_line = @line
      @property_col = col
    end

    # The empty node of properties that a second one or an alias follows:
    # it spans the properties it took.
    def finish_empty(line, column, anchor, tag)
      finish_node(empty_node(line, column, @property_line, @property_col), anchor, tag)
    end

    # Validate the next token without consuming it.
    def check_property(flow)
      start = @i
      line = @line
      ls = @ls
      scan_token(flow ? 1 : 0)
      @i = start
      @line = line
      @ls = ls
    end

    # Whether the `|` or `>` here has only its indicators and a comment after it.
    def block_header_here?
      j = @i + 1
      j += 1 while j < @n && peek(j) != 10 && peek(j) != 13
      len = j < @n ? j - @i : @n - @i - 1
      slice_at(@i + 1, len).match?(/\A(?:[-+][1-9]?|[1-9][-+]?)?(?:[ \t]*(?:#[^\r\n]*)?)(?:[\r\n]|\z)/)
    end

    # Whether the flow collection here ends on its line with a `:` after it.
    def flow_key_here?
      return false unless byte == 91 || byte == 123
      j = @i
      depth = 0
      start = true   # (a quote is one only where a token starts)
      while j < @n
        b = peek(j)
        return false if b == 10 || b == 13
        if start && (b == 34 || b == 39)
          j = quoted_end(j)
          return false if j < 0
          start = false
        elsif b == 91 || b == 123
          depth += 1
          start = true
        elsif b == 93 || b == 125
          depth -= 1
          if depth == 0
            j += 1
            j += 1 while j < @n && (peek(j) == 32 || peek(j) == 9)
            return j < @n && peek(j) == 58 && blank_byte_at?(j + 1)
          end
          start = false
        elsif b == 35 && ws_byte?(peek(j - 1))
          return false
        else
          start = b == 32 || b == 9 || b == 44 || b == 58
        end
        j += 1
      end
      false
    end

    # What cannot follow a property on its line: an alias, a character
    # that starts no token, a block scalar's `|` or `>` with text after it.
    # (An alias alone comes after the end of the document's root.)
    def check_after_property(parent)
      bad = (byte == 42 && (parent >= 0 || mapping_key_here?)) || byte == 64 || byte == 96 || (byte == 63 && blank_at?(1))
      bad = true if (byte == 124 || byte == 62) && !block_header_here?
      return unless bad
      error("did not find expected node content", "while parsing a block node")
    end

    # `indentless`: the node is a key's value, which a sequence at the key's
    # own column may be; under a `-` that column holds the next entry.
    def block_node_or_nil(parent, indentless)
      return nil if eof? || doc_marker?
      return parse_block_sequence(col, true) if indentless && col == parent && seq_entry? && parent >= 0
      parse_block_node(parent, indentless)
    end

    # A tagged scalar keeps its text for the tag to read.
    def parse_tagged(tag, parent, inline)
      return parse_scalar_or_flow(parent, inline) unless tag
      b = byte
      if b == 34 || b == 39
        v = tagged_scalar(tag, parse_quoted(parent), true)
        expect_line_end
        return v
      end
      return parse_scalar_or_flow(parent, inline) if b == 91 || b == 123 || b == 124 || b == 62
      tagged_scalar(tag, parse_plain(parent, inline), false)
    end

    # libyaml's tag handles: `!<x>` is x verbatim, a handle a %TAG declares
    # stands for its prefix, and `!!x` is otherwise the YAML tag
    # tag:yaml.org,2002:x; any other tag stays as written.
    def expand_tag(tag)
      return uri_decode(tag[2, tag.length - 3]) if tag.start_with?("!<") && tag.end_with?(">")
      if tag =~ /\A(![-\w]*!)(.+)\z/
        handle = $1
        suffix = $2
        return uri_decode(@tag_handles[handle]) + uri_decode(suffix) if @tag_handles.key?(handle)
        return "tag:yaml.org,2002:" + uri_decode(suffix) if handle == "!!"
      end
      return uri_decode(@tag_handles["!"]) + uri_decode(tag[1..]) if tag.length > 1 && @tag_handles.key?("!")
      uri_decode(tag)
    end

    # The percent escapes of one URI. A NUL ends it, as in libyaml.
    def uri_decode(uri)
      return uri unless uri.include?("%")
      uri.b.gsub(/%[0-9a-fA-F]{2}/) { |e| e[1, 2].hex.chr }.split("\0".b, 2)[0].to_s.force_encoding("UTF-8")
    end

    def parse_alias
      node_start(@line, col, 0)
      alias_node(anchor_name("an alias"))
    end

    # Is the content at the cursor a mapping key (`key:` then a blank)?
    def mapping_key_here?
      return true if byte == 63 && blank_at?(1)  # explicit `? key`
      j = @i
      b = byte
      if b == 34 || b == 39
        j = quoted_end(j)
        return false if j < 0
        j += 1
        j += 1 while j < @n && (peek(j) == 32 || peek(j) == 9)
        return j < @n && peek(j) == 58 && blank_byte_at?(j + 1)
      end
      return false if b == 91 || b == 123 || b == 124 || b == 62 || b == 35
      while j < @n
        bj = peek(j)
        return false if bj == 10 || bj == 13
        return false if bj == 35 && j > @i && ws_byte?(peek(j - 1))
        return true if bj == 58 && blank_byte_at?(j + 1)
        j += 1
      end
      false
    end

    def blank_byte_at?(j)
      return true if j >= @n
      b = peek(j)
      b == 32 || b == 9 || b == 10 || b == 13
    end

    # The offset of a quoted scalar's closing quote on its own line, or -1.
    def quoted_end(j)
      q = peek(j)
      j += 1
      while j < @n
        b = peek(j)
        return -1 if b == 10 || b == 13
        if q == 39 && b == 39
          return j unless j + 1 < @n && peek(j + 1) == 39
          j += 2
          next
        end
        if q == 34 && b == 92
          j += 2
          next
        end
        return j if b == q
        j += 1
      end
      -1
    end

    # `keyed`: the first key, a flow collection, is `first_key`, already read.
    def parse_block_mapping(indent, keyed = false, first_key = nil)
      start_line = @line
      start_col = keyed ? indent : col
      map_open(false, start_line, start_col)
      h = {}
      claim_anchor(h)
      loop do
        if !keyed && byte == 58 && blank_at?(1)
          error("did not find expected key", "while parsing a block mapping", start_line, start_col)
        end
        if !keyed && byte == 63 && blank_at?(1)
          @i += 1
          indicator_space
          skip_to_content if eol?
          key = parse_block_node(indent)
          skip_to_content
          if col == indent && byte == 58 && blank_at?(1)
            @i += 1
            indicator_space
            # (an explicit key's value may be a block collection that starts
            # on the `:` line: `? a` / `: b: c`, `: - b`)
            value = eol? ? mapping_value(indent) : parse_block_node(indent, true)
          else
            value = nil
          end
          store(h, key, value, false)
        else
          key_tag = nil
          key_anchor = nil
          prop_line = @line
          property_col = col
          while byte == 33 || byte == 38
            if byte == 38 ? key_anchor : key_tag
              scan_key_line(@ls + property_col, start_line, start_col)
            end
            if byte == 38
              key_anchor = anchor_name("an anchor")
            else
              key_tag = scan_tag(false)
              check_handle(key_tag, @line, property_col)
            end
            skip_space
          end
          if key_tag || key_anchor
            error("did not find expected key", "while parsing a block mapping", start_line, start_col) if byte == 42
            error("block sequence entries are not allowed in this context") if seq_entry?
          end
          key_line = @line
          key_col = col
          key_is_text = byte == 34 || byte == 39
          key_is_node = keyed || byte == 91 || byte == 123 || byte == 42
          key_text = nil
          node_props(key_anchor, key_tag, prop_line, property_col) if streaming_events? && (key_tag || key_anchor)
          if key_is_node
            unless keyed
              # (an alias in it to its own anchor is the key itself)
              @early_anchor = same_collection_tag?(key_tag) ? key_anchor : nil
              first_key = parse_flow_node(0)  # (or an alias)
              @early_anchor = nil
              first_key = apply_tag(key_tag, first_key) if key_tag
            end
          else
            if !map_empty?(h) && (byte == 44 || byte == 93 || byte == 125)
              error("did not find expected key", "while parsing a block mapping", start_line, start_col)
            end
            key_text = key_is_text ? parse_quoted(indent) : parse_plain_key
          end
          key =
            if key_is_node
              first_key
            elsif key_tag
              apply_tag(key_tag, tagged_scalar(key_tag, key_text, key_is_text))
            elsif key_is_text
              quoted_scalar(key_text)
            else
              resolve_plain(key_text)
            end
          keyed = false
          key_is_text ||= !key_tag.nil?
          set_anchor(key_anchor, key)
          mark_props(key, prop_line, property_col) if key_tag || key_anchor
          skip_space
          error("could not find expected ':'", "while scanning a simple key", key_line, key_col) unless byte == 58
          @i += 1
          skip_space
          value = mapping_value(indent)
          store(h, key, value, !key_is_text)
        end
        skip_to_content
        break if eof? || doc_marker?
        c = col
        break if c < indent
        if c > indent
          error("did not find expected key", "while parsing a block mapping", start_line, start_col)
        end
        if seq_entry?
          error("did not find expected key", "while parsing a block mapping", start_line, start_col)
        end
      end
      map_end(h)
    end

    def mapping_value(indent)
      if eol?
        node_start(@line, col, 0)
        skip_to_content
        return nil if eof? || doc_marker?
        return parse_block_sequence(indent, true) if col == indent && seq_entry?
        return parse_block_node(indent, true)
      end
      parse_inline_value(indent)
    end

    # `indentless`: the value of a key at the key's own column (`a:\n- 1`),
    # which the next key ends; any other sequence ends only by dedenting.
    def parse_block_sequence(indent, indentless = false)
      start_line = @line
      start_col = col
      seq_open(false, start_line, start_col, indentless)
      a = []
      seq_indentless if indentless
      claim_anchor(a)
      loop do
        @i += 1  # the `-`
        indicator_space
        if eol?
          skip_to_content
          seq_push(a, (eof? || doc_marker? || col <= indent) ? nil : parse_block_node(indent))
        else
          seq_push(a, parse_block_node(indent))
        end
        skip_to_content
        break if eof? || doc_marker?
        c = col
        break if c < indent
        if c == indent
          next if seq_entry?
          break if indentless
        end
        error("did not find expected '-' indicator", "while parsing a block collection", start_line, start_col)
      end
      seq_end(a)
    end

    # ---- plain scalars ----

    # A key's text: up to the `:` that ends it.
    def parse_plain_key
      check_plain_start(false)
      node_start(@line, col, 0)
      start = @i
      loop do
        b = byte
        break if b == 10 || b == 13 || b == 0
        break if b == 58 && blank_at?(1)
        @i += 1
      end
      slice_at(start, @i - start).rstrip
    end

    # A plain scalar in block context, folded over its continuation lines:
    # each further line indented past `parent` joins with a space, and an
    # empty line between two is a line break.
    def parse_plain(parent, inline)
      check_plain_start(false)
      start_line = @line
      start_col = col
      node_start(start_line, start_col, 0)
      text = plain_line(inline)
      loop do
        save_i = @i
        save_ls = @ls
        save_line = @line
        skip_space
        break unless byte == 10 || byte == 13
        lead = break_text
        trail = +""
        newline
        tab = plain_indent(parent)
        while byte == 10 || byte == 13
          trail << break_text
          newline
          tab = plain_indent(parent)
        end
        if tab && !eof?
          error("found a tab character that violates indentation", "while scanning a plain scalar", start_line, start_col)
        end
        if eof? || col <= parent || byte == 35 || doc_marker?
          @i = save_i
          @ls = save_ls
          @line = save_line
          break
        end
        if continuation_is_structure? && mapping_key_here?
          # libyaml points at the `:` that makes the line a key
          @i += 1 until byte == 58 && blank_at?(1)
          error("mapping values are not allowed in this context")
        end
        text << fold_breaks(lead, trail) << plain_line(inline)
      end
      text
    end

    # Skips a continuation line's leading blanks; true when a tab stands
    # where the line's indentation has to be.
    def plain_indent(parent)
      @i += 1 while byte == 32
      tab = byte == 9 && col <= parent
      skip_space
      tab
    end

    # (a `? ` on a plain scalar's continuation line is the scalar's text, as
    # libyaml reads it: only a `key:` or a `- ` there is structure)
    def continuation_is_structure?
      seq_entry? || (mapping_key_here? && !(byte == 63 && blank_at?(1)))
    end

    def plain_line(inline)
      start = @i
      loop do
        b = byte
        break if b == 10 || b == 13 || b == 0
        break if b == 35 && @i > start && ws_byte?(peek(@i - 1))
        if b == 58 && blank_at?(1)
          error("mapping values are not allowed in this context") if inline
          break
        end
        @i += 1
      end
      slice_at(start, @i - start).rstrip
    end

    # ---- quoted scalars ----

    def parse_quoted(parent)
      q = byte
      start_line = @line
      start_col = col
      node_start(start_line, start_col, q)
      @i += 1
      out = +""
      loop do
        if eof?
          error("found unexpected end of stream", "while scanning a quoted scalar", start_line, start_col)
        end
        if @line != start_line && doc_marker?
          error("found unexpected document indicator", "while scanning a quoted scalar", start_line, start_col)
        end
        b = byte
        if q == 39 && b == 39
          if byte(1) == 39
            out << "'"
            @i += 2
            next
          end
          @i += 1
          break
        end
        if q == 34 && b == 34
          @i += 1
          break
        end
        if q == 34 && b == 92
          if byte(1) == 10 || byte(1) == 13
            @i += 1
            newline
            skip_space
            next
          end
          out << escape(start_line, start_col)
          next
        end
        if b == 10 || b == 13 || b == 32 || b == 9
          fold_quoted(out)
          next
        end
        out << read_char
      end
      out
    end

    # Whitespace inside a quoted scalar: trailing spaces before a break are
    # dropped, a single break becomes a space and each further one a break.
    def fold_quoted(out)
      ws_start = @i
      @i += 1 while byte == 32 || byte == 9
      unless byte == 10 || byte == 13
        out << slice_at(ws_start, @i - ws_start)
        return
      end
      lead = break_text
      trail = +""
      newline
      skip_space
      while byte == 10 || byte == 13
        trail << break_text
        newline
        skip_space
      end
      out << fold_breaks(lead, trail)
    end

    def read_char
      b = byte
      len = b < 0x80 ? 1 : b < 0xE0 ? 2 : b < 0xF0 ? 3 : 4
      c = slice_at(@i, len)
      @i += len
      c
    end

    ESCAPES = { "0" => "\0", "a" => "\a", "b" => "\b", "t" => "\t", "\t" => "\t", "n" => "\n",
                "v" => "\v", "f" => "\f", "r" => "\r", "e" => "\e", " " => " ", "\"" => "\"",
                "/" => "/", "\\" => "\\", "N" => "\u0085", "_" => "\u00A0", "L" => "\u2028",
                "P" => "\u2029" }

    def escape(start_line, start_col)
      @i += 1
      c = slice_at(@i, 1)
      @i += 1
      return ESCAPES[c] if ESCAPES.key?(c)
      width = c == "x" ? 2 : c == "u" ? 4 : c == "U" ? 8 : 0
      error("found unknown escape character", "while parsing a quoted scalar", start_line, start_col) if width == 0
      hex = slice_at(@i, width)
      error("did not find expected hexdecimal number", "while parsing a quoted scalar", start_line, start_col) unless hex.match?(/\A\h+\z/) && hex.bytesize == width
      @i += width
      [hex.to_i(16)].pack("U")
    end

    # ---- block scalars ----

    def parse_block_scalar(parent)
      folded = byte == 62
      start_line = @line
      start_col = col
      node_start(start_line, start_col, byte)
      @i += 1
      chomp = 0
      explicit = 0
      2.times do
        b = byte
        if b == 43 && chomp == 0
          chomp = 1
          @i += 1
        elsif b == 45 && chomp == 0
          chomp = -1
          @i += 1
        elsif explicit > 0
          break
        elsif b == 48
          error("found an indentation indicator equal to 0", "while scanning a block scalar", start_line, start_col)
        elsif b >= 49 && b <= 57
          explicit = b - 48
          @i += 1
        end
      end
      skip_space
      skip_comment
      unless eof? || byte == 10 || byte == 13
        error("did not find expected comment or line break", "while scanning a block scalar", start_line, start_col)
      end
      newline unless eof?
      base = parent < 0 ? 0 : parent
      indent = explicit > 0 ? (parent < 0 ? explicit : parent + explicit) : 0
      trailing = +""
      # leading empty lines, and the indentation the first content line sets
      max_indent = 0
      loop do
        @i += 1 while byte == 32 && (indent == 0 || col < indent)
        max_indent = col if col > max_indent
        if byte == 10 || byte == 13
          trailing << break_text
          newline
          next
        end
        break
      end
      if indent == 0
        indent = max_indent
        indent = base + 1 if indent <= base
        indent = 1 if indent < 1
      end
      out = +""
      leading_break = +""
      leading_blank = false
      while col == indent && !eof?
        trailing_blank = byte == 32 || byte == 9
        if folded && leading_break == "\n" && !leading_blank && !trailing_blank
          out << " " if trailing.empty?
          leading_break = +""
        else
          out << leading_break
          leading_break = +""
        end
        out << trailing
        trailing = +""
        leading_blank = byte == 32 || byte == 9
        start = @i
        @i += 1 until eof? || byte == 10 || byte == 13
        out << slice_at(start, @i - start)
        break if eof?
        leading_break = +break_text
        newline
        loop do
          @i += 1 while byte == 32 && col < indent
          if byte == 10 || byte == 13
            trailing << break_text
            newline
            next
          end
          break
        end
      end
      out << leading_break if chomp != -1
      out << trailing if chomp == 1
      if byte == 9 && col < indent
        error("found a tab character where an indentation space is expected", "while scanning a block scalar", start_line, start_col)
      end
      # what follows starts at the line's first column, not inside it
      @i = @ls if col <= indent && !eof?
      out
    end

    # ---- flow collections ----

    def flow_space
      loop do
        skip_space
        skip_comment
        if byte == 10 || byte == 13
          newline
        else
          return
        end
      end
    end

    # The input ended where a node had to be. libyaml marks the end of the
    # stream on the line after the last one when the text has no final break.
    def node_content_error
      line = @line
      line += 1 if @n > 0 && peek(@n - 1) != 10
      error("did not find expected node content", "while parsing a flow node", line, 0)
    end

    def parse_flow_node(depth)
      flow_space
      node_content_error if eof?
      check_flow_node
      b = byte
      if b == 91
        return parse_flow_sequence(depth)
      end
      if b == 123
        return parse_flow_mapping(depth)
      end
      if b == 38 || b == 33
        anchor = nil
        tag = nil
        node_line = @line
        node_col = col
        while byte == 38 || byte == 33 || byte == 42
          if byte == 42 || (byte == 38 ? anchor : tag)
            check_property(true)
            return finish_empty(node_line, node_col, anchor, nil)
          end
          if byte == 38
            anchor = anchor_name("an anchor")
          else
            tag = scan_tag(true)
            check_handle(tag, node_line, node_col)
          end
          property_end
          flow_space
        end
        # (as in parse_properties: the collection takes the anchor at once)
        @early_anchor = same_collection_tag?(tag) ? anchor : nil
        node_props(anchor, tag, node_line, node_col) if streaming_events? && (anchor || tag)
        v =
          if seq_entry?
            nil   # leave the entry for the enclosing flow collection to reject
          elsif tag.nil?
            flow_node_end? ? nil : parse_flow_node(depth)
          elsif byte == 91 || byte == 123 || byte == 34 || byte == 39
            apply_tag(tag, parse_flow_node(depth))
          else
            apply_tag(tag, tagged_scalar(tag, flow_scalar_text, false))
          end
        if streaming_events? && v.nil? && (anchor || tag)
          node_props(nil, nil)
        end
        @early_anchor = nil
        set_anchor(anchor, v)
        mark_props(v, node_line, node_col)
        return v
      end
      return parse_alias if b == 42
      return quoted_scalar(parse_quoted(0)) if b == 34 || b == 39
      resolve_plain(flow_scalar_text)
    end

    # A plain scalar in a flow collection, folded over its lines.
    def flow_scalar_text
      check_plain_start(true)
      line = @line
      c = col
      node_start(line, c, 0)
      text = flow_plain_line(line, c)
      loop do
        break unless byte == 10 || byte == 13
        lead = break_text
        trail = +""
        newline
        skip_space
        while byte == 10 || byte == 13
          trail << break_text
          newline
          skip_space
        end
        part = byte == 35 || doc_marker? ? "" : flow_plain_line(line, c)
        break if part.empty?
        text << fold_breaks(lead, trail) << part
      end
      text
    end

    def flow_plain_line(mark_line, mark_col)
      start = @i
      loop do
        b = byte
        break if b == 0 || b == 44 || b == 91 || b == 93 || b == 123 || b == 125 || b == 10 || b == 13
        if b == 58
          break if blank_at?(1)
          n = byte(1)
          if n == 44 || n == 63 || n == 91 || n == 93 || n == 123 || n == 125
            error("found unexpected ':'", "while scanning a plain scalar", mark_line, mark_col)
          end
        end
        break if b == 35 && @i > start && ws_byte?(peek(@i - 1))
        @i += 1
      end
      slice_at(start, @i - start).strip
    end

    # A `,`, a closing bracket, a `- ` or a `:` stands where a node has to be
    # (a `:` is a token of its own in a flow, so `[:a]` is an error too).
    def flow_node_end?
      byte == 44 || byte == 93 || byte == 125 || byte == 58
    end

    def check_flow_node
      return unless flow_node_end? || seq_entry?
      error("did not find expected node content", "while parsing a flow node")
    end

    def parse_flow_sequence(depth)
      line = @line
      c = col
      @i += 1
      seq_open(true, line, c)
      a = []
      claim_anchor(a)
      loop do
        flow_space
        if byte == 93
          @i += 1
          return seq_end(a)
        end
        node_content_error if eof?
        explicit = byte == 63 && blank_at?(1)
        if explicit
          @i += 1
          flow_space
        end
        key_line = @line
        key_col = col
        if streaming_events? && (explicit || flow_pair_ahead?)
          # Tell the handler of the pair's mapping before its key's events,
          # as the tree's walk does.
          map_open(nil, key_line, key_col)   # (a pair: nil)
          pair = {}
          claim_anchor(pair)
          item = parse_flow_node(depth + 1)
          flow_space
          v = nil
          if byte == 58
            @i += 1
            flow_space
            v = parse_flow_node(depth + 1) unless byte == 44 || byte == 93
          end
          store(pair, item, v, true)
          item = map_end(pair)
          flow_space
        else
          item = parse_flow_node(depth + 1)
          flow_space
          # (a key without `? ` is on one line, with its `:`)
          # and one with it is a pair with no `:` too
          if explicit || (byte == 58 && @line == key_line)
            v = nil
            if byte == 58
              @i += 1
              flow_space
              v = parse_flow_node(depth + 1) unless byte == 44 || byte == 93
            end
            map_open(nil, key_line, key_col)   # (a pair: nil)
            pair = {}
            store(pair, item, v, true)
            item = map_end(pair)
            flow_space
          end
        end
        seq_push(a, item)
        if byte == 44
          @i += 1
        elsif byte != 93
          error("did not find expected ',' or ']'", "while parsing a flow sequence", line, c)
        end
      end
    end

    def parse_flow_mapping(depth)
      line = @line
      c = col
      @i += 1
      map_open(true, line, c)
      h = {}
      claim_anchor(h)
      loop do
        flow_space
        if byte == 125
          @i += 1
          return map_end(h)
        end
        node_content_error if eof?
        explicit = byte == 63 && blank_at?(1)
        @i += 1 if explicit
        flow_space
        key_line = @line
        plain_key = !(byte == 34 || byte == 39)
        key = parse_flow_node(depth + 1)
        flow_space
        value = nil
        if byte == 58 && (explicit || @line == key_line)
          @i += 1
          flow_space
          value = (byte == 44 || byte == 125) ? nil : parse_flow_node(depth + 1)
          flow_space
        end
        store(h, key, value, plain_key)
        if byte == 44
          @i += 1
        elsif byte != 125
          error("did not find expected ',' or '}'", "while parsing a flow mapping", line, c)
        end
      end
    end

    def initialize(src, file, resolver, aliases, symbolize_names)
      @kept = nil
      @file = file
      @raw = src
      @raw_n = src.bytesize
      @bom = src.bytesize >= 3 && src.getbyte(0) == 0xEF && src.getbyte(1) == 0xBB && src.getbyte(2) == 0xBF ? 3 : 0
      @chunk_norm_ends = nil
      @raw_chunk_end = @raw_n < READ_AHEAD ? @raw_n : READ_AHEAD
      @raw_checked = check_utf8_from(0, @raw_chunk_end)
      base = @bom > 0 ? src.byteslice(@bom, @raw_n - @bom) : src.dup
      base = base.force_encoding(Encoding::UTF_8)
      src = normalize_breaks(base)
      @n = src.bytesize
      @norm_valid_limit = @raw_n <= READ_AHEAD ? @n : norm_offset_at_raw(@raw_chunk_end)
      if src.valid_encoding? && src.match?(CONTROL_RE)
        raise SyntaxError.new(@file, 1, 1, 0, "control characters are not allowed", nil)
      end
      @s = src
      @i = 0
      @ls = 0
      @line = 0
      @anchors = {}
      @early_sequence = false
      @early_anchor = nil
      @doc_count = 0
      @res = resolver
      @aliases = aliases
      @symbolize_names = symbolize_names
      @claimed = {}   # the object_id of a collection that has its anchor from its start
      @property_line = 0
      @property_col = 0
    end

    # Psych.load takes the first document and reads no further, so what
    # follows its value is not looked at.
    def finish_document(value, explicit)
      value
    end

    # The hooks of the grammar where a node begins and ends: a load builds the
    # value at once.
    def note_directive(text) = nil
    def doc_start(line, column) = nil
    def doc_marker_at(line) = nil
    def document_start(implicit) = nil
    def node_start(line, column, indicator) = nil
    def node_props(anchor, tag, line = nil, column = nil) = nil
    def flow_pair_ahead? = false
    def streaming_events? = false
    def seq_open(flow, line, column, indentless = false) = nil
    def seq_indentless = nil
    def seq_push(a, v) = a << v
    def seq_end(a) = a
    def map_open(flow, line, column) = nil
    def map_empty?(h) = h.empty?
    def map_end(h) = h
    def quoted_scalar(text) = text
    def mark_props(v, line, column) = v
    def empty_node(line, column, end_line, end_column) = nil

    def alias_node(name)
      raise AliasesNotEnabled.new unless @aliases
      raise AnchorNotDefined.new(name) unless @anchors.key?(name)
      @anchors[name]
    end

    # A node with its tag, under its anchor.
    def finish_node(value, anchor, tag)
      @early_anchor = nil
      value = apply_tag(tag, value) if tag
      set_anchor(anchor, value)
      value
    end

    # The node that an anchor means from its end on. An untagged collection
    # has it from its start (claim_anchor), and an anchor of the same name
    # inside is the newer one.
    def set_anchor(anchor, value)
      return unless anchor
      return if @claimed[value.object_id] == anchor
      @anchors[anchor] = value
    end

    def claim_anchor(v)
      a = @early_anchor
      return unless a
      @early_anchor = nil
      return if @early_sequence && !v.is_a?(Array)
      @anchors[a] = v
      @claimed[v.object_id] = a
    end

    # A tagged scalar's value. A scalar with a tag is not "quoted" for Psych
    # (libyaml reports quoted_implicit only for an untagged one), so the tag
    # alone decides, quoted or plain: `! '3'` is 3, `! ''` is nil.
    def tagged_scalar(tag, text, quoted)
      [:sp_tagged_text, text]
    end

    # Psych::Visitors::ToRuby's reading of a tagged node: #deserialize for a
    # scalar, visit_Psych_Nodes_Sequence and _Mapping for a collection. Where
    # Psych would build an object of a class (a Regexp, a Struct, a program's
    # own class), the class loader decides first: an unpermitted class raises
    # DisallowedClass as in Psych, and a permitted one, which this package
    # cannot build, raises NotImplementedError.
    def apply_tag(tag, value)
      tag = expand_tag(tag)
      raise ArgumentError, "invalid byte sequence in UTF-8" unless tag.valid_encoding?
      if value.is_a?(Hash)
        return tagged_mapping(tag, value)
      end
      if value.is_a?(Array) && !(value.size == 2 && value[0] == :sp_tagged_text)
        return tagged_sequence(tag, value)
      end
      text = value.is_a?(Array) ? value[1] : value.is_a?(String) ? value : ""
      tagged_text(tag, text)
    end

    def tagged_text(tag, text)
      case tag
      when "!binary", "tag:yaml.org,2002:binary"
        text.unpack1("m")
      when "tag:yaml.org,2002:str", "!str", "!ruby/string"
        text
      when "!ruby/object:BigDecimal"
        @res.build_class("BigDecimal")
      when "!ruby/object:DateTime"
        @res.build_class("DateTime")
      when "!ruby/encoding"
        raise NotImplementedError, "YAML tag !ruby/encoding (an Encoding) is not supported in Spinel's psych"
      when "!ruby/object:Complex"
        @res.build_class("Complex")
      when "!ruby/object:Rational"
        @res.build_class("Rational")
      when "!ruby/class", "!ruby/module"
        @res.build_class(text)
      when "tag:yaml.org,2002:float", "!float"
        to_float(@res.tokenize(text))
      when "!ruby/regexp"
        @res.build_class("Regexp")
      when "!ruby/range"
        @res.build_class("Range")
      else
        if tag =~ /\A!(?:str|ruby\/string):(.+)\z/
          @res.build_class($1)
        elsif tag.match?(/\A!ruby\/sym(bol)?:?/)
          @res.symbolize(text)
        else
          @res.tokenize(text)
        end
      end
    end

    # Kernel#Float on what the scalar resolved to, with its errors.
    def to_float(v)
      if v.is_a?(Integer)
        v.to_f
      elsif v.is_a?(Float)
        v
      elsif v.is_a?(String)
        Float(v)
      else
        raise TypeError, "can't convert #{v.inspect} into Float"
      end
    end

    def tagged_sequence(tag, list)
      if tag == "!omap" || tag == "tag:yaml.org,2002:omap"
        raise NotImplementedError, "YAML tag !!omap (a Psych::Omap) is not supported in Spinel's psych"
      end
      @res.build_class($1) if tag =~ /\A!(?:seq|ruby\/array):(.*)\z/
      list
    end

    def tagged_mapping(tag, h)
      if tag =~ /\A!ruby\/struct:?(.*)\z/
        @res.build_class($1.empty? ? "Struct" : $1)
      elsif tag =~ /\A!ruby\/data(?:-with-ivars)?(?::(.*))?\z/
        @res.build_class($1.nil? || $1.empty? ? "Data" : $1)
      elsif tag =~ /\A!ruby\/object:?(.*)\z/
        name = $1.empty? ? "Object" : $1
        return h if name == "Hash"
        @res.build_class(name)
      elsif tag =~ /\A!(?:str|ruby\/string)(?::(.*))?\z/ || tag == "tag:yaml.org,2002:str"
        @res.build_class($1) if $1 && !$1.empty?
        return nil if h.empty?
        # Psych sets the other keys as instance variables of the String, or
        # of nil when there is no "str" key
        raise FrozenError, "can't modify frozen NilClass: nil" unless h.key?("str")
        raise NotImplementedError, "a tagged String with instance variables is not supported in Spinel's psych" unless h.size == 1
        h["str"]
      elsif tag =~ /\A!ruby\/array:(.*)\z/
        @res.build_class($1)
      elsif tag == "!ruby/range"
        @res.build_class("Range")
      elsif tag =~ /\A!ruby\/exception:?(.*)\z/
        @res.build_class($1.empty? ? "Exception" : $1)
      elsif tag == "!set" || tag == "tag:yaml.org,2002:set"
        @res.build_class("Psych::Set")
      elsif tag =~ /\A!ruby\/hash-with-ivars(?::(.*))?\z/
        @res.build_class($1) if $1 && !$1.empty?
        raise NotImplementedError, "YAML tag !ruby/hash-with-ivars is not supported in Spinel's psych"
      elsif tag =~ /\A!(?:map|ruby\/hash):(.*)\z/
        @res.build_class($1)
      elsif tag == "!omap" || tag == "tag:yaml.org,2002:omap"
        @res.build_class("Psych::Omap")
      elsif tag =~ /\A!ruby\/marshalable:(.*)\z/
        @res.build_class($1)
      else
        h
      end
    end

    # A merge key (`<<: *defaults`) folds a mapping, or each of a list of
    # them, into this one, as Psych's ToRuby does; any other key is set.
    def store(h, key, value, plain_key)
      if plain_key && key == "<<"
        if value.is_a?(Hash)
          merge_into(h, value)
          return
        end
        if value.is_a?(Array) && value.all? { |x| x.is_a?(Hash) }
          value.reverse_each { |x| merge_into(h, x) }
          return
        end
      end
      key = key.to_sym if @symbolize_names && key.is_a?(String)
      h[key] = value
    end

    # A mapping merged into itself keeps its entries. One that is in a key of its
    # own is not found again, so the merge adds to it while it walks it.
    def merge_into(h, other)
      return h.merge!(other) unless other.equal?(h)

      # (a key read when the mapping was in itself already is found)
      inside = false
      h.each do |k, v|
        in_key = holds?(k, h, {})
        raise "can't add a new key into hash during iteration" if in_key && !inside
        inside ||= in_key || holds?(v, h, {})
      end
    end

    # Whether the node v is h or has h in it.
    def holds?(v, h, seen)
      return true if v.equal?(h)
      return false unless (v.is_a?(Array) || v.is_a?(Hash)) && !seen[v.object_id]
      seen[v.object_id] = true
      return v.any? { |x| holds?(x, h, seen) } if v.is_a?(Array)

      v.any? { |k, x| holds?(k, h, seen) || holds?(x, h, seen) }
    end

    def resolve_plain(text)
      @res.tokenize(text)
    end
  end

  # ---- loading ----

  def self.safe_load(yaml, permitted_classes: [], permitted_symbols: [], aliases: false, filename: nil,
                     fallback: nil, symbolize_names: false, freeze: false, strict_integer: false, parse_symbols: true)
    resolver = SpResolver.new(permitted_classes, permitted_symbols, strict_integer, parse_symbols)
    sp_load(yaml, resolver, aliases, filename, fallback, symbolize_names, freeze)
  end

  def self.sp_freeze(v, seen)
    if v.is_a?(Array) || v.is_a?(Hash)
      return if seen[v.object_id]
      seen[v.object_id] = true
      if v.is_a?(Array)
        v.each { |e| sp_freeze(e, seen) }
      else
        v.each_pair do |k, e|
          sp_freeze(k, seen)
          sp_freeze(e, seen)
        end
      end
    end
    v.freeze
  end

  # The text of what a load is given: a String, or an IO's.
  def self.sp_source(yaml)
    unless yaml.is_a?(String)
      raise TypeError, "no implicit conversion of #{yaml.nil? ? 'nil' : yaml.class} into String" unless yaml.respond_to?(:read)
      yaml = yaml.read
    end
    yaml
  end

  def self.sp_load(yaml, resolver, aliases, filename, fallback, symbolize_names, freeze)
    src = sp_source(yaml)
    found, value = SpParser.new(src, filename, resolver, aliases, symbolize_names).parse_stream
    return fallback unless found
    sp_freeze(value, {}) if freeze
    value
  end

  # The tag tables a program registers its classes in (activesupport's
  # time_with_zone.rb, actionpack's Parameters): Psych's load_tags maps a
  # tag to the class name a load builds, dump_tags a class to the tag a
  # dump writes. Building or dumping such an object is not done here, so
  # the tables are kept as written and answer what was written.
  @load_tags = {}
  @dump_tags = {}
  @domain_types = {}
  def self.load_tags = @load_tags
  def self.load_tags=(tags)
    @load_tags = tags
  end
  def self.dump_tags = @dump_tags
  def self.dump_tags=(tags)
    @dump_tags = tags
  end
  def self.domain_types = @domain_types
  def self.domain_types=(types)
    @domain_types = types
  end

  def self.add_domain_type(domain, type_tag, &block)
    key = ["tag", domain, type_tag].join(":")
    domain_types[key] = [key, block]
    domain_types["tag:#{type_tag}"] = [key, block]
  end

  def self.add_builtin_type(type_tag, &block)
    key = ["tag", "yaml.org,2002", type_tag].join(":")
    domain_types[key] = [key, block]
  end

  def self.remove_type(type_tag)
    domain_types.delete(type_tag)
  end

  def self.add_tag(tag, klass)
    load_tags[tag] = klass.name
    dump_tags[klass] = tag
  end

  def self.load(yaml, permitted_classes: [Symbol], permitted_symbols: [], aliases: false, filename: nil,
                fallback: nil, symbolize_names: false, freeze: false, strict_integer: false, parse_symbols: true)
    safe_load(yaml, permitted_classes: permitted_classes, permitted_symbols: permitted_symbols, aliases: aliases,
                    filename: filename, fallback: fallback, symbolize_names: symbolize_names, freeze: freeze,
                    strict_integer: strict_integer, parse_symbols: parse_symbols)
  end

  def self.unsafe_load(yaml, filename: nil, fallback: false, symbolize_names: false, freeze: false, strict_integer: false)
    resolver = SpResolver.new([], [], strict_integer, true, false, true)
    sp_load(yaml, resolver, true, filename, fallback, symbolize_names, freeze)
  end

  def self.safe_load_file(filename, permitted_classes: [], permitted_symbols: [], aliases: false, fallback: nil,
                          symbolize_names: false, freeze: false, strict_integer: false, parse_symbols: true)
    safe_load(File.read(filename), permitted_classes: permitted_classes, permitted_symbols: permitted_symbols,
                                   aliases: aliases, filename: filename, fallback: fallback,
                                   symbolize_names: symbolize_names, freeze: freeze,
                                   strict_integer: strict_integer, parse_symbols: parse_symbols)
  end

  def self.load_file(filename, permitted_classes: [Symbol], permitted_symbols: [], aliases: false, fallback: nil,
                     symbolize_names: false, freeze: false, strict_integer: false, parse_symbols: true)
    safe_load(File.read(filename), permitted_classes: permitted_classes, permitted_symbols: permitted_symbols,
                                   aliases: aliases, filename: filename, fallback: fallback,
                                   symbolize_names: symbolize_names, freeze: freeze,
                                   strict_integer: strict_integer, parse_symbols: parse_symbols)
  end

  def self.unsafe_load_file(filename, fallback: false, symbolize_names: false, freeze: false, strict_integer: false)
    unsafe_load(File.read(filename), filename: filename, fallback: fallback,
                                     symbolize_names: symbolize_names, freeze: freeze, strict_integer: strict_integer)
  end

  # Every document of the stream, each built as unsafe_load builds one.
  def self.load_stream(yaml, filename: nil, fallback: [], symbolize_names: false, freeze: false, strict_integer: false)
    resolver = SpResolver.new([], [], strict_integer, true, false, true)
    parser = SpParser.new(sp_source(yaml), filename, resolver, true, symbolize_names)
    docs = []
    while (doc = parser.next_document)[0]
      sp_freeze(doc[1], {}) if freeze
      if block_given?
        yield doc[1]
      else
        docs << doc[1]
      end
    end
    return nil if block_given?
    docs.empty? ? fallback : docs
  end

  def self.safe_load_stream(yaml, filename: nil, permitted_classes: [], aliases: false)
    resolver = SpResolver.new(permitted_classes, [], false, true)
    parser = SpParser.new(sp_source(yaml), filename, resolver, aliases, false)
    docs = []
    while (doc = parser.next_document)[0]
      docs << doc[1]
    end
    return docs unless block_given?
    docs.each { |d| yield d }
    nil
  end

  def self.libyaml_version = [0, 2, 5]

  # ---- dumping ----

  # libyaml's emitter, the block-style half that Psych.dump drives: scalars
  # take the style Psych asks for unless their characters rule it out
  # (yaml_emitter_analyze_scalar / select_scalar_style), lines fold at 80
  # columns, and collections indent two spaces, a sequence under a key at
  # the key's own column.
  class SpEmitter
    # The options are Psych.dump's, read as libyaml's emitter reads them: an
    # indentation outside 2..9 is 2, and a width no wider than two
    # indentations is 80.
    def initialize(resolver, options)
      if (options.key?(:indentation) && options[:indentation].nil?) || (options.key?(:line_width) && options[:line_width].nil?)
        raise TypeError, "no implicit conversion from nil to integer"
      end
      @best_indent = options[:indentation] || 2
      @best_indent = 2 if @best_indent < 2 || @best_indent > 9
      width = options[:line_width]
      if width && width < -1
        raise ArgumentError, "Invalid line_width #{width}, must be non-negative or -1 for unlimited."
      end
      @fold_over = width == -1 ? nil : width
      @best_width = width || 0
      if @best_width < 0
        @best_width = 2_147_483_647
      elsif @best_width <= @best_indent * 2
        @best_width = 80
      end
      @stringify_names = options[:stringify_names] ? true : false
      @version = nil
      @version = "1.1" if options[:header]
      if options.key?(:version)
        v = options[:version]
        @version = v.is_a?(Array) ? v.join(".") : v.is_a?(String) ? v : "1.1"
        raise "incompatible %YAML directive" unless @version == "1.1" || @version == "1.2"
      end
      raise NotImplementedError, "canonical: true is not supported in Spinel's psych dump" if options[:canonical]
      @out = +""
      @column = 0
      @whitespace = true
      @indention = true
      @indent = -1
      @indents = []
      @res = resolver
      @anchors = {}
      @written = {}
    end

    def result
      @out
    end

    def put(str)
      @out << str
      @column += str.length
    end

    def put_break(text = "\n")
      @out << text
      @column = 0
    end

    def write_indent
      ind = @indent >= 0 ? @indent : 0
      put_break if !@indention || @column > ind || (@column == ind && !@whitespace)
      put(" " * (ind - @column)) if @column < ind
      @whitespace = true
      @indention = true
    end

    def write_indicator(ind, need_whitespace, is_whitespace, is_indention)
      put(" ") if need_whitespace && !@whitespace
      put(ind)
      @whitespace = is_whitespace
      @indention = @indention && is_indention
    end

    def increase_indent(flow, indentless)
      @indents << @indent
      if @indent < 0
        @indent = flow ? @best_indent : 0
      elsif !indentless
        @indent += @best_indent
      end
    end

    def decrease_indent
      @indent = @indents.pop
    end

    # The collections the document reaches more than once, numbered in the
    # order their second visit comes, as Psych's Registrar numbers them.
    # Only an Array or a Hash is registered: a String is written each time.
    # (by __id__: a class may define its own object_id)
    def number_anchors(obj, seen)
      return unless obj.is_a?(Array) || obj.is_a?(Hash)
      id = obj.__id__
      if seen.key?(id)
        @anchors[id] = @anchors.size + 1 unless @anchors.key?(id)
        return
      end
      seen[id] = true
      if obj.is_a?(Array)
        obj.each { |x| number_anchors(x, seen) }
      else
        obj.each do |k, v|
          number_anchors(k, seen)
          number_anchors(v, seen)
        end
      end
    end

    # Writes a repeated collection's `&1`, or its `*1` once it has been
    # written: true when the alias stands for the whole node.
    def anchor_or_alias(obj)
      return false if @anchors.empty?
      id = obj.__id__
      n = @anchors[id]
      return false if n.nil?
      if @written.key?(id)
        write_indicator("*#{n}", true, false, false)
        return true
      end
      @written[id] = true
      write_indicator("&#{n}", true, false, false)
      false
    end

    def document(obj)
      number_anchors(obj, {})
      if @version
        put("%YAML #{@version}")
        put_break
      end
      write_indicator("---", true, false, false)
      node(obj, root: true)
      write_indent
      @out
    end

    def node(obj, root: false, sequence: false, mapping: false, simple_key: false)
      return if (obj.is_a?(Hash) || obj.is_a?(Array)) && anchor_or_alias(obj)
      if obj.is_a?(Hash)
        if obj.empty?
          flow_empty("{", "}")
        else
          block_mapping(obj, mapping)
        end
      elsif obj.is_a?(Array)
        if obj.empty?
          flow_empty("[", "]")
        else
          block_sequence(obj, mapping)
        end
      else
        scalar_node(obj, simple_key)
      end
    end

    def flow_empty(open, close)
      write_indicator(open, true, true, false)
      write_indicator(close, false, false, false)
    end

    def block_sequence(arr, in_mapping)
      increase_indent(false, in_mapping && !@indention)
      arr.each do |item|
        write_indent
        write_indicator("-", true, false, true)
        node(item, sequence: true)
      end
      decrease_indent
    end

    def block_mapping(hash, _in_mapping)
      increase_indent(false, false)
      hash.each do |k, v|
        k = k.to_s if @stringify_names && k.is_a?(Symbol)
        write_indent
        if k.is_a?(Hash) || k.is_a?(Array)
          raise NotImplementedError, "a collection as a mapping key is not supported in Spinel's psych dump"
        end
        if simple_key?(k)
          node(k, mapping: true, simple_key: true)
          write_indicator(":", false, false, false)
        else
          # libyaml's complex key: `? ` before it and `: ` on a line of its own
          write_indicator("?", true, false, true)
          node(k, mapping: true)
          write_indent
          write_indicator(":", true, false, true)
        end
        node(v, mapping: true)
      end
      decrease_indent
    end

    # yaml_emitter_check_simple_key for a scalar: one line, 128 characters
    # at most (the `:sym` and `! ''` spellings counted as written).
    def simple_key?(k)
      text = k.is_a?(String) ? k : k.is_a?(Symbol) ? ":#{k}" : k.nil? ? "! ''" : k.to_s
      text.length <= 128 && !text.include?("\n")
    end

    # What Psych's YAMLTree asks for (value, plain/quoted implicitness,
    # style, tag), per class.
    def scalar_node(obj, simple_key)
      if obj.nil?
        if simple_key
          write_indicator("!", true, false, false)
          emit_scalar("", "'", simple_key)
        else
          emit_scalar("", "plain", simple_key)
        end
      elsif obj == true || obj == false || obj.is_a?(Integer)
        emit_scalar(obj.to_s, "plain", simple_key)
      elsif obj.is_a?(Float)
        text = obj.nan? ? ".nan" : obj.infinite? ? (obj > 0 ? ".inf" : "-.inf") : obj.to_s
        emit_scalar(text, "plain", simple_key)
      elsif obj.is_a?(Symbol)
        if obj.to_s.empty?
          write_indicator("!ruby/symbol", true, false, false)
          emit_scalar("", "plain", simple_key)
        else
          emit_scalar(":#{obj}", "plain", simple_key)
        end
      elsif obj.is_a?(String)
        string_node(obj, simple_key)
      else
        raise NotImplementedError, "Psych.dump of a #{obj.class} is not supported in Spinel's psych"
      end
    end

    def string_node(o, simple_key)
      style = "plain"
      if o.encoding == Encoding::BINARY && !o.ascii_only?
        write_indicator("!binary", true, false, false)
        emit_scalar([o].pack("m0"), "|", simple_key)
        return
      elsif o.match?(/\n(?!\Z)/)
        style = "|"
      elsif o == "<<"
        write_indicator("!!str", true, false, false)
        emit_scalar(o, "'", simple_key)
        return
      elsif o == "y" || o == "Y" || o == "n" || o == "N"
        style = "\""
      elsif !@fold_over.nil? && o.length > @fold_over
        style = ">"
      elsif o.match?(/^[^[:word:]][^"]*$/)
        style = "\""
      elsif !@res.tokenize(o).is_a?(String) || o.match?(/\A0[0-7]*[89]/)
        style = "'"
      end
      emit_scalar(o, style, simple_key)
    end

    def emit_scalar(value, style, simple_key)
      a = analyze(value)
      style = "\"" if simple_key && a[:multiline]
      if style == "plain"
        style = "'" unless a[:block_plain]
        style = "'" if value.empty? && simple_key
      end
      style = "\"" if style == "'" && !a[:single]
      style = "\"" if (style == "|" || style == ">") && (!a[:block] || simple_key)
      increase_indent(true, false)
      case style
      when "plain" then write_plain(value, !simple_key)
      when "'" then write_single(value, !simple_key)
      when "\"" then write_double(value, !simple_key)
      when ">" then write_folded(value)
      else write_literal(value)
      end
      decrease_indent
    end

    def space_char?(c)
      c == " "
    end

    def break_char?(c)
      c == "\n" || c == "\r" || c == "\u0085" || c == "\u2028" || c == "\u2029"
    end

    def blankz?(c)
      c.nil? || c == " " || c == "\t" || break_char?(c)
    end

    # libyaml's IS_PRINTABLE, which stops at U+FFFD: a character past it (an
    # emoji) is escaped.
    def printable?(c)
      o = c.ord
      o == 0x0A || (o >= 0x20 && o <= 0x7E) || (o >= 0xA0 && o <= 0xD7FF) ||
        (o >= 0xE000 && o <= 0xFFFD && o != 0xFEFF)
    end

    # yaml_emitter_analyze_scalar
    def analyze(value)
      if value.empty?
        return { multiline: false, block_plain: true, single: true, block: false }
      end
      chars = value.chars
      block_ind = false
      special = false
      line_breaks = false
      leading_space = leading_break = trailing_space = trailing_break = false
      break_space = space_break = previous_space = previous_break = false
      if value.start_with?("---") || value.start_with?("...")
        block_ind = true if blankz?(chars[3])
      end
      preceded_ws = true
      last = chars.size - 1
      chars.each_with_index do |c, i|
        followed_ws = blankz?(chars[i + 1])
        if i == 0
          block_ind = true if "#,[]{}&*!|>'\"%@`".include?(c)
          block_ind = true if (c == "?" || c == ":") && followed_ws
          block_ind = true if c == "-" && followed_ws
        else
          block_ind = true if c == ":" && followed_ws
          block_ind = true if c == "#" && preceded_ws
        end
        special = true unless printable?(c)
        line_breaks = true if break_char?(c)
        if space_char?(c)
          leading_space = true if i == 0
          trailing_space = true if i == last
          break_space = true if previous_break
          previous_space = true
          previous_break = false
        elsif break_char?(c)
          leading_break = true if i == 0
          trailing_break = true if i == last
          space_break = true if previous_space
          previous_break = true
          previous_space = false
        else
          previous_space = false
          previous_break = false
        end
        preceded_ws = blankz?(c)
      end
      block_plain = true
      single = true
      block = true
      block_plain = false if leading_space || leading_break || trailing_space || trailing_break
      block = false if trailing_space
      if break_space
        block_plain = false
        single = false
      end
      if space_break || special
        block_plain = false
        single = false
        block = false
      end
      block_plain = false if line_breaks || block_ind
      { multiline: line_breaks, block_plain: block_plain, single: single, block: block }
    end

    def write_plain(value, allow_breaks)
      put(" ") if !@whitespace && !value.empty?
      spaces = false
      chars = value.chars
      chars.each_with_index do |c, i|
        if space_char?(c)
          if allow_breaks && !spaces && @column > @best_width && chars[i + 1] != " "
            write_indent
          else
            put(c)
          end
          spaces = true
        else
          put(c)
          @indention = false
          spaces = false
        end
      end
      @whitespace = false
      @indention = false
    end

    def write_single(value, allow_breaks)
      write_indicator("'", true, false, false)
      spaces = false
      breaks = false
      chars = value.chars
      last = chars.size - 1
      chars.each_with_index do |c, i|
        if space_char?(c)
          if allow_breaks && !spaces && @column > @best_width && i != 0 && i != last && chars[i + 1] != " "
            write_indent
          else
            put(c)
          end
          spaces = true
        elsif break_char?(c)
          put_break if !breaks && c == "\n"
          put_break(c)
          @indention = true
          breaks = true
        else
          write_indent if breaks
          put("'") if c == "'"
          put(c)
          @indention = false
          spaces = false
          breaks = false
        end
      end
      write_indent if breaks
      write_indicator("'", false, false, false)
    end

    DOUBLE_ESCAPES = { "\0" => "0", "\a" => "a", "\b" => "b", "\t" => "t", "\n" => "n", "\v" => "v",
                       "\f" => "f", "\r" => "r", "\e" => "e", "\"" => "\"", "\\" => "\\",
                       "\u0085" => "N", "\u00A0" => "_", "\u2028" => "L", "\u2029" => "P" }

    def write_double(value, allow_breaks)
      write_indicator("\"", true, false, false)
      spaces = false
      chars = value.chars
      last = chars.size - 1
      chars.each_with_index do |c, i|
        if !printable?(c) || c == "\uFEFF" || break_char?(c) || c == "\"" || c == "\\"
          put("\\")
          if DOUBLE_ESCAPES.key?(c)
            put(DOUBLE_ESCAPES[c])
          else
            o = c.ord
            put(o <= 0xFF ? format("x%02X", o) : o <= 0xFFFF ? format("u%04X", o) : format("U%08X", o))
          end
          spaces = false
        elsif space_char?(c)
          if allow_breaks && !spaces && @column > @best_width && i != 0 && i != last
            write_indent
            put("\\") if chars[i + 1] == " "
          else
            put(c)
          end
          spaces = true
        else
          put(c)
          spaces = false
        end
      end
      write_indicator("\"", false, false, false)
    end

    # yaml_emitter_write_block_scalar_hints, and the break after them
    def block_header(indicator, chars)
      write_indicator(indicator, true, false, false)
      hint = +""
      hint << @best_indent.to_s if space_char?(chars[0]) || break_char?(chars[0])
      if !break_char?(chars[-1])
        hint << "-"
      elsif chars.size == 1 || break_char?(chars[-2])
        hint << "+"
      end
      put(hint) unless hint.empty?
      put_break
      @indention = true
      @whitespace = true
    end

    def write_folded(value)
      chars = value.chars
      block_header(">", chars)
      breaks = true
      leading_spaces = true
      chars.each_with_index do |c, i|
        if break_char?(c)
          if !breaks && !leading_spaces && c == "\n"
            k = i
            k += 1 while k < chars.size && break_char?(chars[k])
            put_break unless blankz?(chars[k])
          end
          put_break
          @indention = true
          breaks = true
        else
          if breaks
            write_indent
            leading_spaces = c == " " || c == "\t"
          end
          if !breaks && c == " " && chars[i + 1] != " " && @column > @best_width
            write_indent
          else
            put(c)
          end
          @indention = false
          breaks = false
        end
      end
    end

    def write_literal(value)
      chars = value.chars
      block_header("|", chars)
      breaks = true
      chars.each do |c|
        if break_char?(c)
          put_break(c)
          @indention = true
          breaks = true
        else
          write_indent if breaks
          put(c)
          @indention = false
          breaks = false
        end
      end
    end
  end

  def self.dump(o, io = nil, options = {})
    options = io if io.is_a?(Hash)
    resolver = SpResolver.new(["Symbol"], [], false, true, true)
    text = SpEmitter.new(resolver, options).document(o)
    if io && !io.is_a?(Hash)
      io.write(text)
      return io
    end
    text
  end

  # The objects as the documents of one stream.
  def self.dump_stream(*objects)
    objects.map { |o| dump(o) }.join
  end

  def self.safe_dump(o, io = nil, permitted_classes: [], permitted_symbols: [], aliases: false, **options)
    sp_check_dump(o, permitted_classes.map { |c| c.to_s }, permitted_symbols.map { |s| s.to_s }, aliases, {},
                  options[:stringify_names] ? true : false)
    dump(o, io, options)
  end

  DUMP_CLASSES = %w[TrueClass FalseClass NilClass Integer Float String Array Hash].freeze
  private_constant :DUMP_CLASSES

  # Psych's RestrictedYAMLTree#accept over the whole value: a collection met
  # twice needs `aliases: true`, and a value of another class or a Symbol
  # needs a permit.
  def self.sp_check_dump(o, classes, symbols, aliases, seen, stringify)
    if o.is_a?(Hash) || o.is_a?(Array)
      if seen.key?(o.__id__)
        raise BadAlias, "Tried to dump an aliased object" unless aliases
        return
      end
      seen[o.__id__] = true
    end
    unless o.is_a?(Symbol)
      # (by the class itself: a subclass of String or Array needs its own permit)
      name = o.class.to_s
      raise DisallowedClass.new("dump", name) unless DUMP_CLASSES.include?(name) || classes.include?(name)
    end
    if o.is_a?(Hash)
      o.each do |k, v|
        sp_check_dump(k, classes, symbols, aliases, seen, stringify) unless stringify && k.is_a?(Symbol)
        sp_check_dump(v, classes, symbols, aliases, seen, stringify)
      end
    elsif o.is_a?(Array)
      o.each { |x| sp_check_dump(x, classes, symbols, aliases, seen, stringify) }
    elsif o.is_a?(Symbol)
      unless classes.include?("Symbol") || symbols.include?(o.to_s)
        raise DisallowedClass.new("dump", "Symbol(#{o.inspect})")
      end
    end
  end
end

class Object
  def to_yaml(options = {})
    Psych.dump(self, options)
  end
end

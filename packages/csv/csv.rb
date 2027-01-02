# Spinel bundled `csv`.
#
# A CSV reader/writer over the RFC 4180 grammar CRuby's csv implements: fields
# separated by col_sep, rows by newline (LF or CRLF), a field optionally quoted
# with quote_char, and a doubled quote_char inside a quoted field standing for
# one literal quote. An empty UNQUOTED field reads as nil and an empty quoted
# one as "", exactly as CRuby answers them.
#
# Covered: CSV.parse / parse_line / read / foreach / generate / generate_line /
# open, the instance reader (#each / #shift / #read / #<<), headers (true,
# :first_row, a header string, or an explicit array) with write_headers,
# Hash rows, CSV::Row and CSV::Table, :numeric / :integer / :float converters,
# skip_blanks, force_quotes, quote_empty, the write_ options, liberal_parsing,
# row_sep, skip_lines, strip, max_field_size, filter, table and instance. A
# quote inside an unquoted field, or text after a quoted one, is
# MalformedCSVError as in CRuby; under liberal_parsing it is read as literal text instead.
#
# Not covered (they raise or are ignored rather than silently misbehave):
# the :time converter (:date and :date_time need `require "date"`), the
# liberal_parsing Hash options, and per-instance encodings.

class CSV
  include Enumerable

  DEFAULT_OPTIONS = {
    col_sep: ",", row_sep: :auto, quote_char: "\"", field_size_limit: nil, max_field_size: nil, converters: nil,
    unconverted_fields: nil, headers: false, return_headers: false, header_converters: nil, skip_blanks: false,
    skip_lines: nil, liberal_parsing: false, nil_value: nil, empty_value: "", strip: false, write_headers: nil,
    quote_empty: true, force_quotes: false, write_converters: nil, write_nil_value: nil, write_empty_value: ""
  }.freeze

  # the csv gem whose behavior this package follows
  VERSION = "3.3.8"

  # Raised for input the grammar cannot accept (an unterminated quoted field),
  # with the row it is in.
  class MalformedCSVError < RuntimeError
    attr_reader :line_number

    def initialize(message, line_number)
      @line_number = line_number
      super("#{message} in line #{line_number}.")
    end

    def lineno = @line_number
  end

  # A field whose bytes are not valid in its encoding.
  class InvalidEncodingError < MalformedCSVError
    attr_reader :encoding

    def initialize(encoding, line_number)
      @encoding = encoding
      super("Invalid byte sequence in #{encoding}", line_number)
    end
  end

  # Rows share the index of the original headers until they add a column.
  class HeaderState
    attr_reader :headers, :index

    def initialize(headers)
      @headers = headers
      @index = CSV.header_index(headers)
    end

    # CSV#headers can expose a live array. Replacing even one string
    # with an equal but unfrozen copy requires a new snapshot.
    def matches?(headers)
      return true if @headers.equal?(headers)
      return false if @headers.size != headers.size
      i = 0
      while i < headers.size
        return false unless @headers[i].equal?(headers[i])
        i += 1
      end
      true
    end
  end

  # One parsed row when headers are in play: the fields, addressable by header
  # name as well as by index.
  class Row
    include Enumerable

    # Each row owns its column list. Only the lookup index is shared,
    # so padding and appending a column affect this row alone.
    def initialize(headers, fields, header_row = false, header_state: nil)
      @headers = headers.dup
      CSV.freeze_headers(@headers) if header_state.nil?
      @fields = fields
      if @headers.size < fields.size
        CSV.pad_columns(@headers, fields.size)
      elsif fields.size < @headers.size
        @fields = CSV.pad_columns(fields.dup, @headers.size)
      end
      @header_row = header_row
      @header_state = header_state
    end

    # A copy owns its columns: a write to it leaves the original alone.
    def initialize_copy(other)
      @headers = @headers.dup
      @fields = @fields.dup
    end

    # a copy, as CRuby answers it: the caller cannot reach the
    # row's own headers through the array it is handed
    def headers
      @headers.dup
    end

    def header_row?
      @header_row
    end

    def field_row?
      !@header_row
    end

    # All the fields, or those the headers, indices and ranges of either name.
    def fields(*selectors)
      return @fields.dup if selectors.empty?
      all = []
      selectors.each do |sel|
        if sel.is_a?(Range)
          from = sel.begin.is_a?(Integer) ? sel.begin : index(sel.begin)
          to = sel.end.is_a?(Integer) ? sel.end : index(sel.end)
          all.concat(@fields.values_at(sel.exclude_end? ? (from...to) : (from..to)))
        elsif sel.is_a?(Array)
          all << field(sel[0], sel[1] || 0)
        else
          all << field(sel)
        end
      end
      all
    end

    def values_at(*selectors)
      fields(*selectors)
    end

    # The row's own Array, for the package's readers.
    def own_fields # :nodoc:
      @fields
    end

    # The first index of `key` in the headers, or nil.
    def header_index_of(key)
      # A header appended by []= can be a mutable String. Check the
      # cached position and fall back to == for renamed or unusual keys.
      st = @header_state
      if !st.nil? && (key.is_a?(String) || key.is_a?(Symbol) || key.nil?)
        idx = st.index
        unless idx.nil?
          i = idx[key]
          return i if !i.nil? && @headers[i] == key
        end
      end
      @headers.index(key)
    end

    def [](key)
      if key.is_a?(Integer) || key.is_a?(Range)
        @fields[key]
      else
        i = header_index_of(key)
        i.nil? ? nil : @fields[i]
      end
    end

    # The field under a header (or at an index), looked for from
    # minimum_index on.
    def field(key, minimum_index = 0)
      return self[key] if minimum_index == 0
      return @fields[minimum_index..-1][key] if key.is_a?(Integer) || key.is_a?(Range)
      i = index(key, minimum_index)
      i.nil? ? nil : @fields[i]
    end

    def index(header, minimum_index = 0)
      return header_index_of(header) if minimum_index == 0
      i = @headers[minimum_index..-1].index(header)
      i.nil? ? nil : i + minimum_index
    end

    def fetch(header, *default)
      raise ArgumentError, "Too many arguments" if default.size > 1
      i = header_index_of(header)
      return @fields[i] unless i.nil?
      return yield(header) if block_given?
      raise KeyError, "key not found: #{header}" if default.empty?
      default[0]
    end

    def dig(key, *rest)
      value = field(key)
      return value if value.nil? || rest.empty?
      raise TypeError, "#{value.class} does not have #dig method" unless value.respond_to?(:dig)
      value.dig(*rest)
    end

    # A table resolves a named column once for rows that still use the
    # original index. A row with extra columns does its own lookup.
    def column_value(key, state, i)
      return self[key] unless @header_state.equal?(state)
      i.nil? ? nil : @fields[i]
    end

    def []=(key, value)
      if key.is_a?(Integer)
        @fields[key] = value
        CSV.pad_columns(@headers, @fields.size) if key >= @headers.size
      else
        i = header_index_of(key)
        if i.nil?
          @headers << key
          @fields << value
          @header_state = HeaderState.new(@headers) unless @header_state.nil?
        else
          @fields[i] = value
        end
      end
    end

    # An Array of two is a header and its field, a Hash one pair for each of
    # its entries, and anything else a field with no header.
    def <<(arg)
      if arg.is_a?(Array) && arg.size == 2
        append_column(arg[0], arg[1])
      elsif arg.is_a?(Hash)
        arg.each { |k, v| append_column(k, v) }
      else
        append_column(nil, arg)
      end
      self
    end

    def push(*args)
      args.each { |arg| self << arg }
      self
    end

    def append_column(header, value) # :nodoc:
      @headers << header
      @fields << value
      @header_state = nil
    end

    # The pair taken out, or [] when the header is not there.
    def delete(key, minimum_index = 0)
      i = key.is_a?(Integer) ? key : index(key, minimum_index)
      return [] if i.nil?
      return nil if i >= @fields.size || i < -@fields.size
      @header_state = nil
      [@headers.delete_at(i), @fields.delete_at(i)]
    end

    def delete_if
      return to_enum(:delete_if) { size } unless block_given?
      i = 0
      while i < @headers.size
        if yield([@headers[i], @fields[i]])
          delete(i)
        else
          i += 1
        end
      end
      self
    end

    def each
      return to_enum(:each) { size } unless block_given?
      i = 0
      while i < @headers.size
        yield [@headers[i], @fields[i]]   # one pair, as CRuby's Row#each yields
        i += 1
      end
      self
    end

    def each_pair
      return to_enum(:each_pair) { size } unless block_given?
      each { |pair| yield pair }
    end

    def empty?
      @fields.empty?
    end

    def size
      @fields.size
    end

    def length
      @fields.size
    end

    def header?(name)
      !header_index_of(name).nil?
    end

    def include?(name)
      !header_index_of(name).nil?
    end

    def member?(name)
      !header_index_of(name).nil?
    end

    def has_key?(name)
      !header_index_of(name).nil?
    end

    def key?(name)
      !header_index_of(name).nil?
    end

    def field?(value)
      @fields.include?(value)
    end

    def to_a
      pairs = []
      i = 0
      while i < @headers.size
        pairs << [@headers[i], @fields[i]]
        i += 1
      end
      pairs
    end

    # a header named twice keeps its first field, the one row[name] answers
    def to_h
      h = {}
      i = 0
      while i < @headers.size
        h[@headers[i]] = @fields[i] unless h.key?(@headers[i])
        i += 1
      end
      h
    end

    def to_hash
      to_h
    end

    def to_ary
      to_a
    end

    def deconstruct
      @fields.dup
    end

    def deconstruct_keys(keys)
      return to_h if keys.nil?
      h = {}
      keys.each { |k| h[k] = self[k] }
      h
    end

    def to_csv(**options)
      CSV.generate_line(@fields, **options)
    end

    def to_s(**options)
      to_csv(**options)
    end

    # equal to a row of the same pairs, or to the Array of them
    def ==(other)
      return @headers == other.headers && @fields == other.own_fields if other.is_a?(Row)
      return to_a == other if other.is_a?(Array)
      false
    end

    def inspect
      s = +"#<CSV::Row"
      i = 0
      while i < @headers.size
        h = @headers[i]
        s << " " << (h.is_a?(Symbol) ? h.to_s : h.inspect) << ":" << @fields[i].inspect
        i += 1
      end
      s << ">"
    end
  end

  # The rows of a headered parse, with the header list kept alongside.
  class Table
    include Enumerable

    attr_reader :mode

    def initialize(rows, headers: nil, header_state: nil)
      @rows = rows
      @headers = headers || (rows.empty? ? [] : rows[0].headers)
      @header_state = header_state
      @mode = :col_or_row
    end

    # CRuby's Table answers the first row's headers (its own list
    # when it holds no rows), as a copy the caller cannot reach the
    # rows through
    def headers
      @rows.empty? ? (@headers.is_a?(Array) ? @headers.dup : @headers) : @rows.first.headers
    end

    def by_col = Table.new(@rows.dup).by_col!
    def by_row = Table.new(@rows.dup).by_row!
    def by_col_or_row = Table.new(@rows.dup)

    def by_col!
      @mode = :col
      self
    end

    def by_row!
      @mode = :row
      self
    end

    def by_col_or_row!
      @mode = :col_or_row
      self
    end

    # Does the key name rows (and not a column) in this mode?
    def row_key?(key) # :nodoc:
      @mode == :row || (@mode == :col_or_row && (key.is_a?(Integer) || key.is_a?(Range)))
    end

    def each
      return to_enum(:each) { @mode == :col ? headers.size : size } unless block_given?
      if @mode == :col
        headers.each_with_index { |h, i| yield [h, @rows.map { |r| r.field(h, i) }] }
      else
        @rows.each { |r| yield r }
      end
      self
    end

    def [](key)
      return @rows[key] if row_key?(key)
      if (key.is_a?(String) || key.is_a?(Symbol)) && !@header_state.nil? && !@header_state.index.nil?
        i = @header_state.index[key]
        @rows.map { |r| r.column_value(key, @header_state, i) }
      else
        @rows.map { |r| r[key] }
      end
    end

    # A row at an index, or a whole column: one value per row from an Array,
    # any other value in every row.
    def []=(key, value)
      if @mode == :row || (@mode == :col_or_row && key.is_a?(Integer))
        @rows[key] = value.is_a?(Array) ? Row.new(headers, value) : value
        return
      end
      unless key.is_a?(Integer)
        # (its own list: a parsed table's is shared with the lookup index)
        @headers = @headers.dup
        @headers << key unless @headers.include?(key)
      end
      @rows.each_with_index do |r, i|
        r[key] = r.header_row? ? key : value.is_a?(Array) ? value[i] : value
      end
    end

    def values_at(*keys)
      by_index = @mode == :row
      if @mode == :col_or_row
        by_index = keys.all? do |k|
          k.is_a?(Integer) || (k.is_a?(Range) && k.begin.is_a?(Integer) && k.end.is_a?(Integer))
        end
      end
      return @rows.map { |r| r.values_at(*keys) } unless by_index
      out = []
      keys.each { |k| k.is_a?(Range) ? out.concat(@rows.values_at(k)) : out << @rows[k] }
      out
    end

    def dig(key, *rest)
      value = self[key]
      return value if value.nil? || rest.empty?
      raise TypeError, "#{value.class} does not have #dig method" unless value.respond_to?(:dig)
      value.dig(*rest)
    end

    def <<(row)
      @rows << (row.is_a?(Array) ? Row.new(headers, row) : row)
      self
    end

    def push(*rows)
      rows.each { |r| self << r }
      self
    end

    def delete(*keys)
      raise ArgumentError, "wrong number of arguments (given 0, expected 1+)" if keys.empty?
      gone = keys.map { |k| delete_one(k) }
      keys.size == 1 ? gone[0] : gone
    end

    def delete_one(key) # :nodoc:
      return @rows.delete_at(key) if @mode == :row || (@mode == :col_or_row && key.is_a?(Integer))
      @headers = @headers.dup
      key.is_a?(Integer) ? @headers.delete_at(key) : @headers.delete(key)
      @rows.map { |r| (r.delete(key) || []).last }
    end

    def delete_if
      return to_enum(:delete_if) { @mode == :col ? headers.size : size } unless block_given?
      if @mode == :col
        headers.each { |h| delete(h) if yield([h, self[h]]) }
      else
        @rows.delete_if { |r| yield r }
      end
      self
    end

    def size
      @rows.size
    end

    def length
      @rows.size
    end

    def empty?
      @rows.empty?
    end

    def last
      @rows.last
    end

    def rows
      @rows
    end

    # equal to a table of the same rows, or to the Array of them
    def ==(other)
      return @rows == other.rows if other.is_a?(Table)
      return @rows == other if other.is_a?(Array)
      false
    end

    def to_a
      out = [headers]
      @rows.each { |r| out << r.fields unless r.header_row? }
      out
    end

    # limit: how many rows to write, counted back from the end when negative
    def to_csv(write_headers: true, limit: nil, **options)
      s = String.new
      s << CSV.generate_line(headers, **options) if write_headers
      n = limit || @rows.size
      n = @rows.size + 1 + n if n < 0
      @rows.each_with_index do |r, i|
        break if i >= n
        s << CSV.generate_line(r.own_fields, **options) unless r.header_row?
      end
      s
    end

    def to_s(**options)
      to_csv(**options)
    end

    def inspect
      "#<CSV::Table mode:#{@mode} row_count:#{@rows.count { |r| !r.header_row? } + 1}>\n" + to_csv(limit: 5)
    end
  end

  # ---- parsing ----

  # Split `str` into rows of raw fields. An unquoted empty field is nil; a
  # quoted one is "". The row terminator is LF, CRLF or CR, and a newline inside
  # a quoted field belongs to the field.
  class RowScanner
    def initialize(str, col_sep, quote_char, skip_blanks, liberal = false,
                   partial: false, line: 1)
      raise ArgumentError, "Cannot parse nil as CSV" if str.nil?
      @col_sep = CSV.normalize_col_sep(col_sep)
      @quote_char = CSV.normalize_quote_char(quote_char)
      @skip_blanks = skip_blanks
      @liberal = liberal
      @line = line
      @sl = @col_sep.bytesize
      @sb = @col_sep.getbyte(0)
      @ql = @quote_char.nil? ? 0 : @quote_char.bytesize
      @qb = @ql > 0 ? @quote_char.getbyte(0) : -1
      @width = @sl > @ql ? @sl : @ql
      @opts_valid_encoding = @col_sep.valid_encoding? &&
                             (@quote_char.nil? || @quote_char.valid_encoding?)
      @col_sep_ascii = @col_sep.ascii_only?
      @quote_char_ascii = @quote_char.nil? || @quote_char.ascii_only?
      @eol = 0
      reset(str, partial: partial)
    end

    def reset(str, partial: false)
      @str = str
      @partial = partial
      @n = str.bytesize
      @limit = partial ? (@n - (@width > 1 ? @width : 2) + 1) : @n
      @last_end = 0
      @valid = str.valid_encoding?
      find_eol if @eol == 0
      @fast = @valid && @opts_valid_encoding &&
              (@col_sep_ascii || @col_sep.encoding == str.encoding) &&
              (@quote_char_ascii || (!@quote_char.nil? && @quote_char.encoding == str.encoding))
      @i = 0
      @from = 0
      @nx0 = -2
      @nx1 = -2
      @nx2 = -2
      @nx3 = -2
    end

    # The line end the text uses first is the one it has to keep to: 10 for
    # "\n", 13 for "\r", 23 for "\r\n", and 0 while none has been seen.
    def find_eol
      cr = @str.byteindex("\r")
      lf = @str.byteindex("\n")
      return if cr.nil? && lf.nil?
      return if @partial && cr == @n - 1
      @eol = cr.nil? || (!lf.nil? && lf < cr) ? 10 : lf == cr + 1 ? 23 : 13
    end

    def wrong_line_end(b, crlf, quoted, value)
      found = crlf ? "\r\n" : b == 13 ? "\r" : "\n"
      if quoted
        raise MalformedCSVError.new("Illegal end-of-line sequence outside of a quoted field <#{found.inspect}>", @line) if @liberal
        raise MalformedCSVError.new("Any value after quoted field isn't allowed", @line)
      end
      raise MalformedCSVError.new("Unquoted fields do not allow new line <#{found.inspect}>", @line) unless value.nil?
      want = @eol == 10 ? "\n" : @eol == 13 ? "\r" : "\r\n"
      raise MalformedCSVError.new("New line must be <#{want.inspect}> not <#{found.inspect}>", @line)
    end

    def last_end
      @last_end
    end

    # the number of the row next_row answered last
    def lineno
      @line - 1
    end

    # The text of the row next_row answered last, with its line end.
    def line
      @i > @from ? @str.byteslice(@from, @i - @from) : nil
    end

    def next_row
      str = @str
      n = @n
      limit = @limit
      i = @i
      @from = i
      return nil if i >= limit
      col_sep = @col_sep
      quote_char = @quote_char
      sl = @sl
      sb = @sb
      ql = @ql
      qb = @qb
      fast = @fast
      partial = @partial
      eol = @eol
      liberal = @liberal
      skip_blanks = @skip_blanks
      nx0 = @nx0
      nx1 = @nx1
      nx2 = @nx2
      nx3 = @nx3
      row = []
      field = nil
      quoted = false
      started = false

      while i < limit
        j = i
        if fast
          j = n
          if sl == 1 && ql <= 1
            b = str.getbyte(i)
            j = i if b == 10 || b == 13 || b == sb || b == qb
          end
          if j == n
            if nx0 == -2 || (nx0 >= 0 && nx0 < i)
              q = str.byteindex("\n", i)
              nx0 = q.nil? ? -1 : q
            end
            j = nx0 if nx0 >= 0 && nx0 < j
            if nx1 == -2 || (nx1 >= 0 && nx1 < i)
              q = str.byteindex("\r", i)
              nx1 = q.nil? ? -1 : q
            end
            j = nx1 if nx1 >= 0 && nx1 < j
            unless quote_char.nil?
              if nx2 == -2 || (nx2 >= 0 && nx2 < i)
                q = str.byteindex(quote_char, i)
                nx2 = q.nil? ? -1 : q
              end
              j = nx2 if nx2 >= 0 && nx2 < j
            end
            if nx3 == -2 || (nx3 >= 0 && nx3 < i)
              q = str.byteindex(col_sep, i)
              nx3 = q.nil? ? -1 : q
            end
            j = nx3 if nx3 >= 0 && nx3 < j
          end
        else
          while j < n
            b = str.getbyte(j)
            break if b == 10 || b == 13
            break if b == qb && (ql == 1 || CSV.bytes_at?(str, j, quote_char, ql))
            break if b == sb && (sl == 1 || CSV.bytes_at?(str, j, col_sep, sl))
            j += 1
          end
        end
        if j > i
          piece = str.byteslice(i, j - i)
          field = field.nil? ? piece : field + piece
          started = true
        end
        i = j
        break if i >= limit
        b = str.getbyte(i)

        if b == sb && (sl == 1 || CSV.bytes_at?(str, i, col_sep, sl))
          row << (field.nil? ? (quoted ? "" : nil) : field)
          field = nil
          quoted = false
          started = true
          i += sl
        elsif !quote_char.nil? && b == qb && (ql == 1 || CSV.bytes_at?(str, i, quote_char, ql)) && (!field.nil? || quoted)
          raise MalformedCSVError.new("Illegal quoting", @line) unless liberal
          field = field.nil? ? quote_char : field + quote_char
          i += ql
        elsif !quote_char.nil? && b == qb && (ql == 1 || CSV.bytes_at?(str, i, quote_char, ql))
          quoted = true
          started = true
          i += ql
          s0 = i
          doubled = false
          closed = false
          while !closed
            if fast
              p = nil
              if ql == 1
                k = i
                lim = i + 16 < n ? i + 16 : n
                while k < lim
                  if str.getbyte(k) == qb
                    p = k
                    break
                  end
                  k += 1
                end
              end
              if p.nil?
                p = str.byteindex(quote_char, i)
                if p.nil?
                  if partial
                    @i = limit
                    return nil
                  end
                  raise MalformedCSVError.new("Unclosed quoted field", @line)
                end
              end
              i = p
            else
              while i < n
                break if str.getbyte(i) == qb && (ql == 1 || CSV.bytes_at?(str, i, quote_char, ql))
                i += 1
              end
              if i >= n
                if partial
                  @i = limit
                  return nil
                end
                raise MalformedCSVError.new("Unclosed quoted field", @line)
              end
            end
            if partial && i + ql >= limit
              @i = limit
              return nil
            end
            if i + ql < n && CSV.bytes_at?(str, i + ql, quote_char, ql)
              doubled = true
              i += ql + ql
            else
              closed = true
            end
          end
          piece = str.byteslice(s0, i - s0)
          piece = piece.gsub(quote_char + quote_char, quote_char) if doubled
          field = field.nil? ? piece : field + piece
          i += ql
          if i < n
            b = str.getbyte(i)
            unless b == 10 || b == 13 || (b == sb && (sl == 1 || CSV.bytes_at?(str, i, col_sep, sl)))
              raise MalformedCSVError.new("Any value after quoted field isn't allowed", @line) unless liberal
              field = quote_char + field + quote_char
            end
          end
        else
          crlf = b == 13 && i + 1 < n && str.getbyte(i + 1) == 10
          if crlf ? eol != 23 && eol != 13 : b != eol
            # (with no quotes it is a character like another)
            wrong_line_end(b, crlf, quoted, field) unless quote_char.nil?
            piece = str.byteslice(i, 1)
            field = field.nil? ? piece : field + piece
            started = true
            i += 1
            next
          end
          i += eol == 23 ? 2 : 1
          row << (field.nil? ? (quoted ? "" : nil) : field) if started
          @last_end = i
          @from = i if skip_blanks && row.empty?
          unless skip_blanks && row.empty?
            check_encoding(row) unless @valid
            @line += 1
            @i = i
            @nx0 = nx0
            @nx1 = nx1
            @nx2 = nx2
            @nx3 = nx3
            return row
          end
          row = []
          field = nil
          quoted = false
          started = false
        end
      end

      @i = limit
      return nil if partial
      row << (field.nil? ? (quoted ? "" : nil) : field) if started
      check_encoding(row) unless @valid
      return nil if row.empty?
      @line += 1
      row
    end

    def check_encoding(row)
      row.each { |f| raise InvalidEncodingError.new(f.encoding, @line) unless f.nil? || f.valid_encoding? }
    end
  end

  class FileRowScanner
    # bom: a UTF-8 byte order mark ahead of the first row is not data, for a
    # file CSV opened itself.
    def initialize(file, col_sep, quote_char, skip_blanks, liberal, bom: false)
      @file = file
      @chunk_size = 32_768
      buf = file.read(@chunk_size)
      if buf.nil?
        @buf = ""
        @eof = true
        @scanner = nil
      else
        buf.force_encoding(file.external_encoding || Encoding::UTF_8)
        buf = buf.byteslice(3, buf.bytesize - 3) if bom && buf.getbyte(0) == 0xEF && buf.start_with?("\uFEFF")
        @buf = buf
        @eof = file.eof?
        @scanner = RowScanner.new(@buf, col_sep, quote_char, skip_blanks, liberal,
                                  partial: !@eof)
      end
    end

    # the chunk being scanned, for row_sep's auto detection
    def buf
      @buf
    end

    def lineno
      @scanner.nil? ? 0 : @scanner.lineno
    end

    def line
      @scanner.nil? ? nil : @scanner.line
    end

    def next_row
      scanner = @scanner
      return nil if scanner.nil?
      loop do
        row = scanner.next_row
        return row unless row.nil?
        return nil if @eof
        used = scanner.last_end
        left = @buf.bytesize - used
        part = @file.read(left > @chunk_size ? left : @chunk_size)
        if part.nil?
          @eof = true
          return nil if left == 0
          @buf = @buf.byteslice(used, left)
          scanner.reset(@buf, partial: false)
        else
          part.force_encoding(@file.external_encoding || Encoding::UTF_8)
          @buf = left == 0 ? part : @buf.byteslice(used, left) + part
          @eof = @file.eof?
          scanner.reset(@buf, partial: !@eof)
        end
      end
    end
  end

  # The scanner for the options RowScanner's one pass has no room for:
  # row_sep, skip_lines, strip, max_field_size. It holds the whole text.
  class OptionScanner
    def initialize(str, col_sep, quote_char, skip_blanks, liberal, opts)
      @encoding = str.encoding
      @valid = str.valid_encoding?
      @str = str.b
      @n = @str.bytesize
      @i = 0
      @line = 1
      @col_sep = CSV.normalize_col_sep(col_sep).b
      quote_char = CSV.normalize_quote_char(quote_char)
      @quote = quote_char.nil? ? nil : quote_char.b
      @skip_blanks = skip_blanks
      @liberal = liberal
      row_sep = opts[:row_sep]
      row_sep = CSV.detect_row_sep(@str) if row_sep.nil? || row_sep == :auto
      @row_sep = row_sep.to_s.b
      @skip_lines = opts[:skip_lines]
      unless @skip_lines.nil? || @skip_lines.is_a?(String) || @skip_lines.is_a?(Regexp) || @skip_lines.respond_to?(:match)
        raise ArgumentError, ":skip_lines has to respond to #match: #{@skip_lines.inspect}"
      end
      limit = opts[:field_size_limit]
      @max = opts[:max_field_size] || (limit.nil? ? nil : limit - 1)
      @strip = strip_list(opts[:strip])
      # where the next of each separator is, or past the end
      @next_col = -1
      @next_row = -1
      @next_quote = -1
      @quoted = false
    end

    # what strip takes off, a character each
    def strip_list(strip)
      return [] unless strip
      list = [" ", "\t", "\f", "\v"]
      if strip.is_a?(String)
        raise ArgumentError, ":strip must not be an empty String" if strip.empty?
        raise ArgumentError, ":strip doesn't support 2 or more characters yet" if strip.length > 1
        list = [strip.b]
      end
      if list.any? { |c| @col_sep.start_with?(c) || @col_sep.end_with?(c) }
        shown = strip.is_a?(String) ? Regexp.escape(strip) : "true"
        raise ArgumentError, "The provided strip (#{shown}) and col_sep (#{Regexp.escape(@col_sep)}) options are incompatible."
      end
      raise NotImplementedError, "strip: with quote_char: nil is not supported in Spinel's csv" if @quote.nil?
      list
    end

    def lineno
      @line - 1
    end

    def line
      @i > @from ? @str.byteslice(@from, @i - @from).force_encoding(@encoding) : nil
    end

    def next_row
      @from = @i
      skip_lines unless @skip_lines.nil?
      row = []
      while true
        skip_strip
        value = scan_field
        unless value.nil?
          skip_strip
          value.force_encoding(@encoding)
          raise InvalidEncodingError.new(@encoding, @line) unless @valid || value.valid_encoding?
          broken("Field size exceeded: #{value.size} > #{@max}") if !@max.nil? && value.size > @max
        end
        if at?(@col_sep)
          @i += @col_sep.bytesize
          row << value
        elsif at?(@row_sep)
          @i += @row_sep.bytesize
          blank = row.empty? && value.nil?
          row << value unless blank
          unless blank && @skip_blanks
            @line += 1
            return row
          end
          @from = @i
          skip_lines unless @skip_lines.nil?
        elsif @i >= @n
          return nil if row.empty? && value.nil?
          row << value
          @line += 1
          return row
        else
          wrong_end(value)
        end
      end
    end

    def at?(sep)
      @str.getbyte(@i) == sep.getbyte(0) && (sep.bytesize == 1 || @str.byteslice(@i, sep.bytesize) == sep)
    end

    def skip_strip
      return if @strip.empty?
      while (c = @strip.find { |x| at?(x) })
        @i += c.bytesize
      end
    end

    def skip_lines
      while @i < @n
        stop = @str.byteindex(@row_sep, @i) || @n
        line = @str.byteslice(@i, stop - @i).force_encoding(@encoding)
        pattern = @skip_lines
        skip = pattern.is_a?(String) ? line.include?(pattern) : pattern.match(line)
        return unless skip
        @i = stop + @row_sep.bytesize
        @i = @n if @i > @n
        @from = @i
      end
    end

    def scan_field
      @quoted = !@quote.nil? && at?(@quote)
      from = @i
      value = nil
      if @quoted
        value = +"".b
        @i += @quote.bytesize
        while true
          stop = @str.byteindex(@quote, @i)
          broken("Unclosed quoted field") if stop.nil?
          value << @str.byteslice(@i, stop - @i)
          @i = stop + @quote.bytesize
          break unless at?(@quote)
          value << @quote
          @i += @quote.bytesize
        end
        return value unless @liberal
        skip_strip
      end
      start = @i
      @i = field_end
      return value if @i == start
      value = @str.byteslice(from, @i - from)
      while (c = @strip.find { |x| value.end_with?(x) })
        value = value.byteslice(0, value.bytesize - c.bytesize)
      end
      value
    end

    # Where an unquoted field stops: a separator, a quote (but under
    # liberal_parsing), or a line end, which it may not hold.
    def field_end
      @next_col = @str.byteindex(@col_sep, @i) || @n if @next_col < @i
      @next_row = @str.byteindex(@row_sep, @i) || @n if @next_row < @i
      stop = @next_col < @next_row ? @next_col : @next_row
      return stop if @quote.nil?
      @next_quote = @liberal ? @n : @str.byteindex(@quote, @i) || @n if @next_quote < @i
      stop = @next_quote if @next_quote < stop
      k = @i
      while k < stop
        b = @str.getbyte(k)
        return k if b == 10 || b == 13
        k += 1
      end
      stop
    end

    def broken(message)
      raise MalformedCSVError.new(message, @line)
    end

    def wrong_end(value)
      eol = at?("\r\n") ? "\r\n" : at?("\n") ? "\n" : at?("\r") ? "\r" : nil
      if @quoted
        broken("Illegal end-of-line sequence outside of a quoted field <#{eol.inspect}>") if @liberal && !eol.nil?
        broken("Any value after quoted field isn't allowed")
      end
      broken("Unquoted fields do not allow new line <#{eol.inspect}>") if !value.nil? && !eol.nil?
      broken("Illegal quoting") if eol.nil?
      broken("New line must be <#{@row_sep.inspect}> not <#{eol.inspect}>")
    end
  end

  # The line end a text uses first, as csv's `row_sep: :auto` finds it.
  def self.detect_row_sep(text) # :nodoc:
    cr = text.byteindex("\r")
    lf = text.byteindex("\n")
    return "\n" if cr.nil? || (!lf.nil? && lf < cr)
    lf == cr + 1 ? "\r\n" : "\r"
  end

  READ_OPTIONS = [:row_sep, :skip_lines, :strip, :max_field_size, :field_size_limit, :nil_value, :empty_value,
                  :return_headers].freeze
  private_constant :READ_OPTIONS

  # The options a reader's own keywords do not name, checked.
  def self.read_options(opts) # :nodoc:
    return opts if opts.empty?
    unknown = opts.keys.reject { |k| READ_OPTIONS.include?(k) }
    return opts if unknown.empty?
    raise ArgumentError, "unknown keyword#{unknown.size > 1 ? "s" : ""}: #{unknown.map(&:inspect).join(", ")}"
  end

  # The row that `return_headers: true` puts ahead of the others.
  def self.header_row(headers, raw) # :nodoc:
    Row.new(headers, raw, true)
  end

  # Do the options need OptionScanner?
  def self.scan_options?(opts) # :nodoc:
    opts.any? { |k, v| v && v != :auto && k != :nil_value && k != :empty_value && k != :return_headers }
  end

  # The rows of a String, or of an IO read as they are asked for.
  def self.scanner_for(src, col_sep, quote_char, skip_blanks, liberal, bom = false, opts = {})
    if scan_options?(opts)
      raise ArgumentError, "Cannot parse nil as CSV" if src.nil?
      unless src.is_a?(String)
        encoding = src.external_encoding || Encoding::UTF_8
        src = (src.read || "").dup.force_encoding(encoding)
        src = src.byteslice(3, src.bytesize - 3) if bom && src.start_with?("\uFEFF")
      end
      return OptionScanner.new(src, col_sep, quote_char, skip_blanks, liberal, opts)
    end
    if src.nil? || src.is_a?(String) || !src.respond_to?(:read)
      return RowScanner.new(src, col_sep, quote_char, skip_blanks, liberal)
    end
    FileRowScanner.new(src, normalize_col_sep(col_sep), normalize_quote_char(quote_char), skip_blanks, liberal, bom: bom)
  end

  def self.split_rows(str, col_sep, quote_char, skip_blanks, liberal = false)
    scanner = RowScanner.new(str, col_sep, quote_char, skip_blanks, liberal)
    rows = []
    while (r = scanner.next_row)
      rows << r
    end
    rows
  end

  # A header -> first-index Hash for `headers`, or nil when a header is
  # of a kind whose eql? and == part ways (a Float, say), where only
  # the linear Array#index scan answers as CRuby's Row does.
  def self.header_index(headers)
    idx = {}
    i = 0
    while i < headers.size
      h = headers[i]
      return nil unless h.is_a?(String) || h.is_a?(Symbol) || h.nil?
      # A mutable name added by []= can later shadow any name after it.
      break if h.is_a?(String) && !h.frozen?
      idx[h] = i unless idx.key?(h)
      i += 1
    end
    idx
  end

  def self.freeze_headers(headers)
    headers.each { |h| h.freeze if h.is_a?(String) }
  end

  # Freeze the original strings once, even when no data row follows.
  def self.header_index_state(headers)
    freeze_headers(headers)
    HeaderState.new(headers)
  end

  def self.pad_columns(columns, width)
    columns << nil while columns.size < width
    columns
  end

  # CRuby's col_sep check, with its message: nil, and a value whose
  # to_s is empty, are ArgumentErrors. Any other value names its
  # separator through to_s (a Symbol or an Integer included).
  def self.normalize_col_sep(col_sep)
    raise ArgumentError.new(":col_sep must be 1 or more characters: #{col_sep.inspect}") if col_sep.nil?
    given = col_sep
    col_sep = col_sep.to_s
    unless col_sep.bytesize >= 1
      raise ArgumentError.new(":col_sep must be 1 or more characters: #{given.inspect}")
    end
    col_sep.frozen? ? col_sep : col_sep.dup
  end

  # CRuby's quote_char check, with its message: nil turns quoting
  # off; any other value is read through to_s and must name one
  # character.
  def self.normalize_quote_char(quote_char)
    return nil if quote_char.nil?
    quote_char = quote_char.to_s
    unless quote_char.length == 1
      raise ArgumentError.new(":quote_char has to be nil or a single character String")
    end
    quote_char.frozen? ? quote_char : quote_char.dup
  end

  def self.bytes_at?(str, i, pat, pl)
    return false if i + pl > str.bytesize
    k = 0
    while k < pl
      return false if str.getbyte(i + k) != pat.getbyte(k)
      k += 1
    end
    true
  end

  # What a converter that takes two arguments is told of its field.
  FieldInfo = Struct.new(:index, :line, :header)

  ConverterEncoding = Encoding::UTF_8
  DateMatcher = /\A(?:(\w+,?\s+)?\w+\s+\d{1,2},?\s+\d{2,4}|\d{4}-\d{2}-\d{2})\z/
  DateTimeMatcher =
    /\A(?:(\w+,?\s+)?\w+\s+\d{1,2}\s+\d{1,2}:\d{1,2}:\d{1,2},?\s+\d{2,4}|\d{4}-\d{2}-\d{2}(?:[T\s]\d{2}:\d{2}(?::\d{2}(?:\.\d+)?(?:[+-]\d{2}(?::\d{2})|Z)?)?)?)\z/

  # What the converters below run. They stand apart from CSV's own methods, as
  # the Hash is built when the file loads: a call of a method of CSV there
  # would make a program that only requires csv carry all of it.
  module FieldConversion # :nodoc:
    # what Integer() or Float() accepts (" 7", "0x10", "1_000"), or the field
    def self.to_integer(f) # :nodoc:
      i = Integer(f, exception: false)
      i.nil? ? f : i
    end

    def self.to_float(f) # :nodoc:
      x = Float(f, exception: false)
      x.nil? ? f : x
    end

    def self.to_date(f) # :nodoc:
      return f unless f.is_a?(String) && f.match?(DateMatcher)
      if defined?(Date) && defined?(Date::GREGORIAN)
        begin
          Date.parse(f)
        rescue ArgumentError
          f
        end
      else
        raise NotImplementedError, 'the :date converter needs `require "date"` in Spinel\'s csv'
      end
    end

    def self.to_date_time(f) # :nodoc:
      return f unless f.is_a?(String) && f.match?(DateTimeMatcher)
      if defined?(DateTime) && defined?(Date::GREGORIAN)
        begin
          DateTime.parse(f)
        rescue ArgumentError
          f
        end
      else
        raise NotImplementedError, 'the :date_time converter needs `require "date"` in Spinel\'s csv'
      end
    end

    def self.to_time(f) # :nodoc:
      return f unless f.is_a?(String) && f.match?(DateTimeMatcher)
      raise NotImplementedError, "the :time converter is not supported in Spinel's csv"
    end
  end

  # The converters by name. A program can add its own, a lambda or an Array of
  # names; the reader looks a name up here.
  Converters = {
    integer: ->(f) { FieldConversion.to_integer(f) },
    float: ->(f) { FieldConversion.to_float(f) },
    numeric: [:integer, :float],
    date: ->(f) { FieldConversion.to_date(f) },
    date_time: ->(f) { FieldConversion.to_date_time(f) },
    time: ->(f) { FieldConversion.to_time(f) },
    all: [:date_time, :numeric]
  }

  HeaderConverters = {
    downcase: ->(h) { h.downcase },
    symbol: ->(h) { h.downcase.gsub(/[^\s\w]+/, "").strip.gsub(/\s+/, "_").to_sym },
    symbol_raw: ->(h) { h.to_sym }
  }

  # The converters a reader was given, in order: names, lambdas, or an Array
  # of either. Each field goes through them until one answers a non-String.
  class FieldsConverter
    INTEGER = Converters[:integer]
    FLOAT = Converters[:float]

    # A nil field becomes nil_value first, and an empty one empty_value.
    def initialize(spec, for_headers = false, nil_value: nil, empty_value: "")
      @for_headers = for_headers
      @nil_value = nil_value
      @empty_value = empty_value
      @static = !nil_value.nil? || empty_value != ""
      @procs = []
      @kinds = []
      if spec.is_a?(Array)
        spec.each { |c| add(c) }
      elsif !spec.nil?
        add(spec)
      end
    end

    # a nil spec converts nothing
    def self.for(spec, for_headers = false, opts = {})
      if !opts.empty? && (opts.key?(:nil_value) || opts.key?(:empty_value))
        return new(spec, for_headers, nil_value: opts[:nil_value], empty_value: opts.fetch(:empty_value, ""))
      end
      spec.nil? || spec == [] ? nil : new(spec, for_headers)
    end

    # The converters as CSV#converters shows them: a name, or a lambda with none.
    def names
      table = @for_headers ? HeaderConverters : Converters
      @procs.map do |converter|
        found = table.find { |_, value| value.equal?(converter) }
        found.nil? ? converter : found[0]
      end
    end

    def add(converter)
      if converter.is_a?(Proc)
        @kinds << (converter.arity == 1 ? :one : :two)
        @procs << converter
        return
      end
      found = (@for_headers ? HeaderConverters : Converters)[converter]
      if found.is_a?(Array)
        found.each { |name| add(name) }
      elsif found.nil?
        # csv's own error for a name it does not know, when a field reaches it
        @kinds << :unknown
        @procs << INTEGER
      else
        # (the two numeric converters are called directly)
        @kinds << (found.equal?(INTEGER) ? :integer : found.equal?(FLOAT) ? :float : found.arity == 1 ? :one : :two)
        @procs << found
      end
    end

    def convert(fields, headers, lineno)
      out = []
      i = 0
      while i < fields.size
        out << convert_field(fields[i], i, headers, lineno)
        i += 1
      end
      out
    end

    def convert_field(field, index, headers, lineno)
      if @static
        if field.nil?
          field = @nil_value
        elsif field.is_a?(String) && field.empty?
          field = @empty_value
        end
      end
      k = 0
      while k < @kinds.size
        return field if field.nil? && @for_headers
        kind = @kinds[k]
        if kind == :integer
          field = FieldConversion.to_integer(field) unless field.nil?
        elsif kind == :float
          field = FieldConversion.to_float(field) unless field.nil?
        elsif kind == :unknown
          raise NoMethodError, "undefined method 'arity' for nil"
        elsif kind == :one
          field = @procs[k].call(field)
        else
          header = headers.nil? ? nil : headers[index]
          field = @procs[k].call(field, FieldInfo.new(index, lineno, header))
        end
        return field unless field.is_a?(String)
        k += 1
      end
      field
    end
  end

  # The converter a writer's fields go through, or nil for none.
  def self.write_converter(converters, nil_value, empty_value) # :nodoc:
    return nil if (converters.nil? || converters == []) && nil_value.nil? && empty_value == ""
    # (csv looks no name up for a writer)
    unless converters.nil? || (converters.is_a?(Array) ? converters : [converters]).all? { |c| c.is_a?(Proc) }
      raise TypeError, "no implicit conversion of nil into String"
    end
    FieldsConverter.new(converters, nil_value: nil_value, empty_value: empty_value)
  end

  # The columns `force_quotes: [0, "name"]` quotes; true and false as they are.
  def self.force_quotes_columns(force_quotes, headers) # :nodoc:
    return force_quotes unless force_quotes.is_a?(Array)
    out = []
    force_quotes.each do |column|
      if column.is_a?(Integer)
        out << column
      elsif column.is_a?(String) || column.is_a?(Symbol)
        if headers.nil?
          raise ArgumentError, ":headers is required when you use field name in :force_quotes: " \
                               "#{column.inspect}: #{force_quotes.inspect}"
        end
        index = headers.index(column.to_s)
        out << index unless index.nil?
      else
        raise ArgumentError, ":force_quotes element must be field index or field name: " \
                             "#{column.inspect}: #{force_quotes.inspect}"
      end
    end
    out
  end

  # The fields of a row to write: a Row's, or anything's that has a collect.
  def self.fields_to_write(row, needs = "collect") # :nodoc:
    return row if row.is_a?(Array)
    return row.own_fields if row.is_a?(Row)
    return row.to_a if row.is_a?(Struct) || row.is_a?(Enumerable)
    raise NoMethodError, "undefined method '#{needs}' for #{row.nil? ? "nil" : "an instance of #{row.class}"}"
  end

  def self.convert_row(fields, converter, headers = nil, lineno = 0)
    converter.nil? ? fields : converter.convert(fields, headers, lineno)
  end

  def self.parse_header_list(headers, col_sep, quote_char)
    # the caller's array is copied: rows keep their headers as
    # parsed, whatever the caller later does to its own array
    return headers.dup if headers.is_a?(Array)
    return parse_line(headers, col_sep: col_sep, quote_char: quote_char) if headers.is_a?(String)
    nil
  end

  def self.parse(str, col_sep: ",", quote_char: "\"", headers: false,
                 skip_blanks: false, converters: nil, header_converters: nil, liberal_parsing: false,
                 encoding: nil, **options)
    conv = FieldsConverter.for(converters, false, read_options(options))
    hconv = FieldsConverter.for(header_converters, true, options)
    src = if encoding && str.is_a?(String)
            str.dup.force_encoding(encoding)
          elsif (block_given? || !converters.nil?) && str.is_a?(String) && !str.frozen?
            str.dup
          else
            str
          end
    hdrs = parse_header_list(headers, col_sep, quote_char)
    infer = headers == true || headers == :first_row || (headers.is_a?(String) && hdrs.nil?)
    raw = hdrs
    hdrs = convert_row(hdrs, hconv) unless hdrs.nil?
    scanner = scanner_for(src, col_sep, quote_char, skip_blanks, liberal_parsing, false, options)

    if hdrs.nil? && !infer
      out = []
      while (r = scanner.next_row)
        if block_given?
          yield convert_row(r, conv, nil, scanner.lineno)
        else
          out << convert_row(r, conv, nil, scanner.lineno)
        end
      end
      return nil if block_given?
      return out
    end

    hstate = hdrs.nil? ? nil : header_index_state(hdrs)
    rows = []
    if options[:return_headers] && !hdrs.nil?
      head = header_row(hdrs, raw)
      block_given? ? yield(head) : rows << head
    end
    while (r = scanner.next_row)
      if hdrs.nil?
        hdrs = convert_row(r, hconv, nil, scanner.lineno)
        hstate = header_index_state(hdrs)
        next unless options[:return_headers]
        head = header_row(hdrs, r)
        block_given? ? yield(head) : rows << head
      else
        row = Row.new(hdrs, convert_row(r, conv, hdrs, scanner.lineno), header_state: hstate)
        if block_given?
          yield row
        else
          rows << row
        end
      end
    end
    return nil if block_given?
    hdrs = [] if hdrs.nil?
    Table.new(rows, headers: hdrs, header_state: hstate)
  end

  def self.parse_line(str, col_sep: ",", quote_char: "\"", headers: false,
                      skip_blanks: false, converters: nil, header_converters: nil, liberal_parsing: false,
                      encoding: nil, **options)
    str = str.dup.force_encoding(encoding) if encoding && str.is_a?(String)
    conv = FieldsConverter.for(converters, false, read_options(options))
    hconv = FieldsConverter.for(header_converters, true, options)
    explicit = parse_header_list(headers, col_sep, quote_char)
    infer = headers == true || headers == :first_row || (headers.is_a?(String) && explicit.nil?)
    scanner = scanner_for(str, col_sep, quote_char, skip_blanks, liberal_parsing, false, options)
    if infer
      raw = scanner.next_row
      return nil if raw.nil?
      hdrs = convert_row(raw, hconv, nil, 1)
      return header_row(hdrs, raw) if options[:return_headers]
      data = scanner.next_row
      return nil if data.nil?
      return Row.new(hdrs, convert_row(data, conv, hdrs, scanner.lineno))
    end
    return header_row(convert_row(explicit, hconv), explicit) if options[:return_headers] && !explicit.nil?
    row = scanner.next_row
    return nil if row.nil?
    unless explicit.nil?
      explicit = convert_row(explicit, hconv)
      return Row.new(explicit, convert_row(row, conv, explicit, scanner.lineno))
    end
    convert_row(row, conv, nil, scanner.lineno)
  end

  # An explicit file encoding leaves a leading byte order mark in the field.
  def self.file_encoding(options) # :nodoc:
    default = !options.key?(:encoding) && !options.key?(:external_encoding)
    external = options.delete(:external_encoding)
    encoding = options.delete(:encoding)
    encoding = external || encoding
    return ["UTF-8", true] if encoding.is_a?(String) && encoding.upcase.split(":").first == "BOM|UTF-8"
    [encoding, default]
  end

  def self.open_file(path, mode, encoding) # :nodoc:
    return File.open(path, mode) unless encoding
    File.open(path, mode, encoding: encoding)
  end

  def self.read(path, col_sep: ",", quote_char: "\"", headers: false,
                skip_blanks: false, converters: nil, header_converters: nil, liberal_parsing: false,
                 **options)
    encoding, bom = file_encoding(options)
    text = if encoding
             File.open(path, "r", encoding: encoding) { |file| file.read }
           else
             File.read(path)
           end
    text = text.byteslice(3, text.bytesize - 3) if bom && text.start_with?("\uFEFF")
    parse(text, col_sep: col_sep, quote_char: quote_char,
          headers: headers, skip_blanks: skip_blanks, converters: converters, header_converters: header_converters,
          liberal_parsing: liberal_parsing, **options)
  end

  def self.readlines(path, col_sep: ",", quote_char: "\"", headers: false,
                     skip_blanks: false, converters: nil, header_converters: nil, liberal_parsing: false,
                 **options)
    read(path, col_sep: col_sep, quote_char: quote_char, headers: headers,
         skip_blanks: skip_blanks, converters: converters, header_converters: header_converters,
         liberal_parsing: liberal_parsing, **options)
  end

  def self.foreach(path, mode = "r", col_sep: ",", quote_char: "\"", headers: false,
                   skip_blanks: false, converters: nil, header_converters: nil, liberal_parsing: false,
                 **options)
    unless block_given?
      return Enumerator.new do |y|
        foreach(path, mode, col_sep: col_sep, quote_char: quote_char, headers: headers, skip_blanks: skip_blanks,
                            converters: converters, header_converters: header_converters,
                            liberal_parsing: liberal_parsing, **options) { |row| y << row }
      end
    end
    encoding, bom = file_encoding(options)
    file = open_file(path, mode, encoding)
    begin
      col_sep = normalize_col_sep(col_sep)
      quote_char = normalize_quote_char(quote_char)
      conv = FieldsConverter.for(converters, false, read_options(options))
      hconv = FieldsConverter.for(header_converters, true, options)
      hdrs = parse_header_list(headers, col_sep, quote_char)
      raw = hdrs
      hdrs = convert_row(hdrs, hconv) unless hdrs.nil?
      yield header_row(hdrs, raw) if options[:return_headers] && !hdrs.nil?
      hstate = hdrs.nil? ? nil : header_index_state(hdrs)
      want_hdrs = headers == true || headers == :first_row || (headers.is_a?(String) && hdrs.nil?)
      scanner = scanner_for(file, col_sep, quote_char, skip_blanks, liberal_parsing, bom, options)
      while (r = scanner.next_row)
        if want_hdrs
          hdrs = convert_row(r, hconv, nil, scanner.lineno)
          hstate = header_index_state(hdrs)
          want_hdrs = false
          yield header_row(hdrs, r) if options[:return_headers]
        elsif hdrs.nil?
          yield convert_row(r, conv, nil, scanner.lineno)
        else
          yield Row.new(hdrs, convert_row(r, conv, hdrs, scanner.lineno), header_state: hstate)
        end
      end
      nil
    ensure
      file.close
    end
  end

  # ---- generating ----

  # Whether CRuby would quote `s`: it holds a line end, or any
  # character of col_sep or of quote_char (a "::" separator quotes
  # "c:d" for its ":", an "ab" separator quotes "plain"). A
  # one-byte separator and quote take the fast path in append_field.
  # For invalid encodings keep the whole-string checks.
  def self.quote_needed?(s, col_sep, quote_char)
    unless col_sep.valid_encoding? && quote_char.valid_encoding? && s.valid_encoding?
      return s.include?(col_sep) || s.include?(quote_char) ||
             s.include?("\n") || s.include?("\r")
    end
    return true if s.include?("\n") || s.include?("\r")
    # Skip adjacent repetitions in either string.
    i = 0
    while i < col_sep.length
      c = col_sep[i]
      return true if (i == 0 || col_sep[i - 1] != c) && s.include?(c)
      i += 1
    end
    i = 0
    while i < quote_char.length
      c = quote_char[i]
      return true if (i == 0 || quote_char[i - 1] != c) && s.include?(c)
      i += 1
    end
    false
  end

  # A separator made of one repeated ASCII character (e.g. "::")
  # needs the same single-byte test as a comma.
  def self.separator_byte(sep)
    b = sep.getbyte(0)
    return -1 if b.nil? || b > 127
    i = 1
    while i < sep.bytesize
      return -1 if sep.getbyte(i) != b
      i += 1
    end
    b
  end

  def self.append_field(out, value, col_sep, quote_char, force_quotes, quote_empty, sb, qb)
    return if value.nil? && !force_quotes
    s = value.to_s
    n = s.bytesize
    need = force_quotes || (n == 0 && quote_empty)
    unless need
      # Check all four delimiters in one pass on short fields. For
      # long fields the C searches in include? are cheaper.
      if sb >= 0 && qb >= 0 && n <= 32
        i = 0
        while i < n
          b = s.getbyte(i)
          if b == qb || b == 10 || b == 13 || b == sb
            need = b != sb || col_sep.bytesize == 1 || s.valid_encoding? ||
                   quote_needed?(s, col_sep, quote_char)
            break
          end
          i += 1
        end
      elsif col_sep.bytesize == 1 && quote_char.bytesize == 1
        need = s.include?(col_sep) || s.include?(quote_char) || s.include?("\n") || s.include?("\r")
      else
        need = quote_needed?(s, col_sep, quote_char)
      end
    end
    if need
      out << quote_char
      out << (s.include?(quote_char) ? s.gsub(quote_char, quote_char + quote_char) : s)
      out << quote_char
    else
      out << s
    end
  end

  # One CSV line (with its row separator) for `row`.
  def self.generate_line(row, col_sep: ",", quote_char: "\"", row_sep: "\n",
                         force_quotes: false, quote_empty: true, write_converters: nil,
                         write_nil_value: nil, write_empty_value: "", encoding: nil)
    raise NoMethodError, "undefined method 'collect' for nil" if row.is_a?(Hash)
    converter = write_converter(write_converters, write_nil_value, write_empty_value)
    fields = convert_row(fields_to_write(row, "each"), converter, nil, 1)
    line = format_line(fields, col_sep, quote_char, row_sep, force_quotes_columns(force_quotes, nil), quote_empty)
    encoding.nil? ? line : line.force_encoding(output_encoding(encoding))
  end

  def self.output_encoding(encoding) # :nodoc:
    target = Encoding.find(encoding)
    unless target == Encoding::BINARY || target == Encoding::UTF_8
      raise NotImplementedError, "CSV: unsupported encoding #{target}"
    end
    target
  end

  def self.format_line(fields, col_sep, quote_char, row_sep, force_quotes, quote_empty) # :nodoc:
    col_sep = col_sep.nil? ? "" : col_sep.to_s unless col_sep.is_a?(String)
    row_sep = row_sep == :auto ? "\n" : row_sep.to_s unless row_sep.is_a?(String)
    # Only the reader accepts a non-String quote_char through to_s.
    sb = separator_byte(col_sep)
    qb = quote_char.bytesize == 1 ? quote_char.getbyte(0) : -1
    out = String.new
    forced = force_quotes.is_a?(Array) ? force_quotes : nil
    force = forced.nil? && force_quotes ? true : false
    i = 0
    size = fields.size
    while i < size
      out << col_sep if i > 0
      force = forced.include?(i) unless forced.nil?
      append_field(out, fields[i], col_sep, quote_char, force, quote_empty, sb, qb)
      i += 1
    end
    out << row_sep
    out
  end

  # CSV.generate { |csv| csv << row } -- the accumulated string.
  def self.generate(str = +"", col_sep: ",", quote_char: "\"", row_sep: "\n",
                    force_quotes: false, quote_empty: true,
                    headers: false, write_headers: nil, write_converters: nil,
                    write_nil_value: nil, write_empty_value: "", encoding: nil)
    target = encoding.nil? ? nil : output_encoding(encoding)
    str.force_encoding(target) if target
    csv = new(str, col_sep: col_sep, quote_char: quote_char,
              row_sep: row_sep, force_quotes: force_quotes, quote_empty: quote_empty,
              headers: headers, write_converters: write_converters,
              write_nil_value: write_nil_value, write_empty_value: write_empty_value)
    # the rows go onto the String handed in, which the call answers
    csv.append_to(str, write_headers, target)
    yield csv
    str
  end

  def self.generate_lines(rows, **options)
    generate(**options) do |csv|
      rows.each { |row| csv << row }
    end
  end

  # The file as a Table of numbers and Strings under Symbol headers.
  def self.table(path, headers: true, converters: :numeric, header_converters: :symbol, **options)
    read(path, headers: headers, converters: converters, header_converters: header_converters, **options)
  end

  module Lock__
    native_func :lock,   [], :void, "sp_sched_table_lock"
    native_func :unlock, [], :void, "sp_sched_table_unlock"
  end
  private_constant :Lock__

  # The CSV made for `data` and these options before, or a new one. A table is
  # never changed once it is in @instances: another with the new CSV in it
  # replaces it, if no thread has replaced it meanwhile.
  def self.instance(data = $stdout, **options)
    key = [data.object_id, options]
    made = nil
    csv = nil
    until csv
      table = @instances || {}
      csv = table[key]
      break if csv
      made ||= new(data, **options)
      added = table.merge({ key => made })
      Lock__.lock
      if @instances.nil? || table.equal?(@instances)
        @instances = added
        csv = made
      end
      Lock__.unlock
    end
    return csv unless block_given?
    yield csv
  end

  # Hands each row of `input` to the block, then writes it to `output`. An
  # option goes to both sides, or to one under in_/input_ or out_/output_.
  def self.filter(input = nil, output = nil, **options)
    in_options = {}
    out_options = {}
    options.each do |key, value|
      name = key.to_s
      if name.start_with?("in_", "input_")
        in_options[name.sub(/\Ain(?:put)?_/, "").to_sym] = value
      elsif name.start_with?("out_", "output_")
        out_options[name.sub(/\Aout(?:put)?_/, "").to_sym] = value
      else
        in_options[key] = value
        out_options[key] = value
      end
    end
    source = new(input || ARGF, **in_options)
    sink = new(output || $stdout, **out_options)
    if in_options[:headers] && out_options[:headers] == true && out_options[:write_headers]
      first = source.shift
      unless first.nil?
        if first.is_a?(Row)
          names = first.headers
          yield names
          sink << names
        end
        yield first
        sink << first
      end
    end
    source.each do |row|
      yield row
      sink << row
    end
  end

  # CSV.open(path, "w") { |csv| csv << row } / CSV.open(path) { |csv| csv.each }
  # The file is open for the block, or until #close when there is none.
  def self.open(path, mode = "r", col_sep: ",", quote_char: "\"", row_sep: :auto,
                force_quotes: false, quote_empty: true, headers: false,
                write_headers: nil, skip_blanks: false, converters: nil, header_converters: nil,
                liberal_parsing: false, write_converters: nil,
                 write_nil_value: nil, write_empty_value: "", **options)
    encoding, bom = file_encoding(options)
    file = open_file(path, mode, encoding)
    begin
      csv = new(file, col_sep: col_sep, quote_char: quote_char,
                row_sep: row_sep, force_quotes: force_quotes, quote_empty: quote_empty,
                headers: headers, write_headers: write_headers,
                skip_blanks: skip_blanks, converters: converters, header_converters: header_converters,
                liberal_parsing: liberal_parsing, write_converters: write_converters,
                write_nil_value: write_nil_value, write_empty_value: write_empty_value, **options)
      csv.skip_bom if bom
    rescue ::Exception
      file.close
      raise
    end
    return csv unless block_given?
    begin
      yield csv
    ensure
      csv.close
    end
  end

  # ---- instance ----

  # A reader over `data` and a writer into it: a String, whose rows go over
  # what it holds from its start (as csv's StringIO writes them), or an IO.
  def initialize(data, col_sep: ",", quote_char: "\"", row_sep: :auto,
                 force_quotes: false, quote_empty: true, headers: false,
                 write_headers: nil, skip_blanks: false, converters: nil, header_converters: nil,
                 liberal_parsing: false, write_converters: nil,
                 write_nil_value: nil, write_empty_value: "", encoding: nil, **options)
    raise ArgumentError, "Cannot parse nil as CSV" if data.nil?
    if data.is_a?(String)
      @string = encoding ? data.to_s.dup.force_encoding(encoding) : data
      @io = nil
    elsif data.respond_to?(:read) || data.respond_to?(:write)
      @string = ""
      @io = data
    else
      raise TypeError, "no implicit conversion of #{data.class} into String"
    end
    @write_pos = 0
    @peeked = nil
    @headers_returned = false
    @closed = false
    @bom = false
    @scanner = nil
    @liberal_parsing = liberal_parsing
    @col_sep = col_sep
    @quote_char = quote_char
    @row_sep = row_sep
    @force_quotes = force_quotes
    @quote_empty = quote_empty
    @write_headers = write_headers
    hconv = FieldsConverter.for(header_converters, true, CSV.read_options(options))
    @infer_headers = false
    @raw_headers = nil
    if headers.is_a?(String)
      parsed = CSV.parse_line(headers, col_sep: col_sep, quote_char: quote_char)
      @raw_headers = parsed
      if parsed.nil?
        @headers = headers
        @read_headers = nil
        @write_header_list = nil
        @infer_headers = true
      else
        parsed = CSV.convert_row(parsed, hconv)
        @headers = parsed
        @read_headers = parsed
        @write_header_list = parsed
      end
    elsif headers.is_a?(Array)
      @raw_headers = headers
      headers = CSV.convert_row(headers, hconv)
      @headers = headers
      @read_headers = headers
      @write_header_list = headers
    else
      @headers = headers
      @read_headers = nil
      @write_header_list = nil
      @infer_headers = (headers == true || headers == :first_row)
    end
    @skip_blanks = skip_blanks
    @options = CSV.read_options(options)
    @options = @options.merge(row_sep: row_sep) unless row_sep.nil? || row_sep == :auto
    @converters = FieldsConverter.new(converters, nil_value: options[:nil_value],
                                                  empty_value: options.fetch(:empty_value, ""))
    @header_converters = hconv || FieldsConverter.new(nil, true)
    @pos = 0
    @header_state = nil
    @write_lineno = nil
    @force_columns = nil
    # (the header row is written as it is)
    @write_converter = nil
    if @write_headers && !@write_header_list.nil?
      write_line(@write_header_list)
    end
    @write_converter = CSV.write_converter(write_converters, write_nil_value, write_empty_value)
  end

  def string
    return @string if @io.nil?
    @io.string
  end

  # generate's writer: after what the String holds.
  def append_to(str, write_headers, target) # :nodoc:
    @write_encoding = target
    @write_pos = str.bytesize
    @write_headers = write_headers
    return if !write_headers || @write_header_list.nil?
    converter = @write_converter
    @write_converter = nil
    write_line(@write_header_list)
    @write_converter = converter
  end

  def skip_bom # :nodoc:
    @bom = true
  end

  def converters
    @converters.names
  end

  def header_converters
    @header_converters.names
  end

  def skip_blanks?
    @skip_blanks
  end

  def force_quotes?
    @force_quotes
  end

  def return_headers?
    @options.fetch(:return_headers, false)
  end

  # (unconverted_fields: is not taken)
  def unconverted_fields?
    nil
  end

  def skip_lines
    @options[:skip_lines]
  end

  def field_size_limit
    @options[:field_size_limit] || (@options[:max_field_size].nil? ? nil : @options[:max_field_size] + 1)
  end

  def max_field_size
    @options[:max_field_size] || (@options[:field_size_limit].nil? ? nil : @options[:field_size_limit] - 1)
  end

  # Is the next row to read the header row?
  def header_row?
    @infer_headers && @read_headers.nil?
  end

  # The text of the row read last.
  def line
    @scanner.nil? ? nil : @scanner.line
  end

  def pos
    @io.nil? ? @write_pos : @io.pos
  end

  def to_io
    @io
  end

  def path
    @io.respond_to?(:path) ? @io.path : nil
  end

  def flush
    @io.flush unless @io.nil?
    self
  end

  def close
    @closed = true
    @io.close unless @io.nil?
    nil
  end

  def closed?
    @io.nil? ? @closed : @io.closed?
  end

  def encoding
    (@io.nil? ? @string.encoding : @io.external_encoding) || Encoding::UTF_8
  end

  # the readers answer the normalized separators and raise on
  # invalid ones, as CRuby's do: its checks run at first use, not
  # at construction
  def col_sep
    CSV.normalize_col_sep(@col_sep)
  end

  def quote_char
    CSV.normalize_quote_char(@quote_char)
  end

  # Auto detection uses the first physical line end, even inside quotes.
  def row_sep
    col_sep
    quote_char
    return "" if @row_sep.nil?
    return @row_sep.to_s unless @row_sep == :auto
    text = @string
    unless @io.nil? || !@write_lineno.nil?
      sc = open_scanner
      text = sc.buf if sc.is_a?(FileRowScanner)
    end
    CSV.detect_row_sep(text)
  end

  # The read position counts logical input rows, including a consumed
  # header. A writer has its own count, including write_headers.
  def lineno
    @write_lineno || @pos
  end

  def inspect
    type = @io.nil? ? "StringIO" : @io.equal?($stdout) ? "$stdout" : @io.equal?($stdin) ? "$stdin" : @io.equal?($stderr) ? "$stderr" : @io.class.to_s
    at = path
    type += " io_path:#{at.inspect}" unless at.nil?
    s = +"#<CSV io_type:#{type} encoding:#{encoding} lineno:#{lineno} col_sep:#{col_sep.inspect} row_sep:#{row_sep.inspect}"
    quote = quote_char
    s << " quote_char:#{quote.inspect}" unless quote.nil?
    s << " skip_blanks:true" if @skip_blanks
    s << " liberal_parsing:true" if liberal_parsing?
    hdrs = headers
    s << " headers:#{hdrs.inspect}" if hdrs
    s << ">"
    s
  end

  def headers
    return nil unless @headers
    return @write_header_list || @headers if @read_headers.nil?
    if @header_state.nil?
      @header_state = CSV.header_index_state(@read_headers.dup)
    elsif @header_state.headers.equal?(@read_headers)
      # Expose one editable copy of the inferred names. Explicit header
      # arrays already belong to the caller.
      @read_headers = @read_headers.dup
    end
    @read_headers
  end

  def write_headers?
    @write_headers
  end

  def liberal_parsing?
    @liberal_parsing ? true : false
  end

  # Adds a converter for the rows (or the headers) still to be read.
  def convert(name = nil, &block)
    @converters.add(name.nil? ? block : name)
  end

  def header_convert(name = nil, &block)
    @header_converters.add(name.nil? ? block : name)
  end

  # The rows are scanned as they are asked for, so an error is raised at its
  # own row. A String is read from where the last write ended, and the next
  # write goes to its end, as with StringIO's one position.
  def open_scanner
    sc = @scanner
    return sc unless sc.nil?
    raise IOError, "not opened for reading" if @closed
    src = @io
    if @io.nil?
      src = @write_pos == 0 ? @string.dup : @string.byteslice(@write_pos, @string.bytesize) || +""
      @write_pos = @string.bytesize
    end
    @scanner = CSV.scanner_for(src, @col_sep, @quote_char, @skip_blanks, @liberal_parsing, @bom, @options)
  end

  # The next row as it was read, past an inferred header row.
  def next_fields
    unless @peeked.nil?
      r = @peeked
      @peeked = nil
      return r
    end
    scanner = open_scanner
    if @infer_headers && @read_headers.nil?
      first = scanner.next_row
      return nil if first.nil?
      @raw_headers = first
      @pos += 1
      @read_headers = CSV.convert_row(first, @header_converters, nil, 1)
      @header_state = CSV.header_index_state(@read_headers)
    end
    scanner.next_row
  end

  # Is there no row left? A row that cannot be read is still one.
  def eof?
    return false unless @peeked.nil?
    @peeked = next_fields
    @peeked.nil? && !header_due?
  rescue MalformedCSVError
    false
  end

  def eof
    eof?
  end

  # Has return_headers a header row still to answer?
  def header_due? # :nodoc:
    @options[:return_headers] && !@headers_returned && !@read_headers.nil? && !@raw_headers.nil?
  end

  def shift
    row = next_fields
    if header_due?
      @headers_returned = true
      # (the row read ahead waits, or the end does)
      @peeked = row
      return CSV.header_row(@read_headers, @raw_headers)
    end
    if !@read_headers.nil? && (@header_state.nil? || !@header_state.matches?(@read_headers))
      @header_state = CSV.header_index_state(@read_headers.dup)
    end
    return nil if row.nil?
    @pos += 1
    fields = CSV.convert_row(row, @converters, @read_headers, @pos)
    return fields if @read_headers.nil?
    CSV::Row.new(@read_headers, fields, header_state: @header_state)
  end

  def gets
    shift
  end

  def readline
    shift
  end

  def each
    return to_enum(:each) unless block_given?
    while (r = shift)
      yield r
    end
    nil
  end

  # The rows left, as a Table when there are headers.
  def read
    out = to_a
    return out unless @infer_headers || !@read_headers.nil?
    CSV::Table.new(out, headers: @read_headers)
  end

  def readlines
    read
  end

  def to_a
    out = []
    while (r = shift)
      out << r
    end
    out
  end

  def rewind
    @scanner = nil
    @peeked = nil
    @headers_returned = false
    @write_pos = 0
    @io.rewind unless @io.nil?
    @read_headers = nil if @infer_headers
    @header_state = nil
    @pos = 0
    @write_lineno = 0 unless @write_lineno.nil?
    0
  end

  def write_line(fields)
    @force_columns = CSV.force_quotes_columns(@force_quotes, @write_header_list) if @force_columns.nil?
    fields = CSV.convert_row(CSV.fields_to_write(fields), @write_converter, nil, (@write_lineno || 0) + 1)
    line = CSV.format_line(fields, @col_sep, @quote_char, @row_sep, @force_columns, @quote_empty)
    line.force_encoding(@write_encoding) if @write_encoding
    if !@io.nil?
      @io.write(line)
    elsif @closed || @string.frozen?
      raise IOError, "not opened for writing"
    elsif @write_pos == @string.bytesize
      @string << line
      @write_pos += line.bytesize
    else
      @string.bytesplice(@write_pos, [line.bytesize, @string.bytesize - @write_pos].min, line)
      @write_pos += line.bytesize
    end
    @write_lineno = (@write_lineno || 0) + 1
  end

  def <<(row)
    if row.is_a?(Hash)
      if @write_header_list.nil?
        raise NoMethodError.new("undefined method 'collect' for nil")
      end
      fields = @write_header_list.map { |h| row[h] }
      write_line(fields)
    else
      if @write_header_list.nil? && (@headers == true || @headers.is_a?(String))
        fields = row.is_a?(Row) ? row.fields : row
        @write_header_list = fields if fields.is_a?(Array)
      end
      write_line(row)
    end
    self
  end

  def add_row(row)
    self << row
  end

  def puts(row)
    self << row
  end
end

# CSV.instance by a shorter name: CSV("a,b") { |csv| csv.read }
def CSV(*args, **options, &block)
  CSV.instance(*args, **options, &block)
end

class Array
  def to_csv(**options)
    CSV.generate_line(self, **options)
  end
end

class String
  def parse_csv(**options)
    CSV.parse_line(self, **options)
  end
end

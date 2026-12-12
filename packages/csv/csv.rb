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
# skip_blanks, force_quotes, quote_empty and liberal_parsing. A quote inside
# an unquoted field, or text after a quoted one, is MalformedCSVError as in
# CRuby; under liberal_parsing it is read as literal text instead.
#
# Not covered (they raise or are ignored rather than silently misbehave):
# converters by name beyond the numeric family, header converters, the
# liberal_parsing Hash options, per-instance encodings, and the by_col/by_row
# Table access modes.

class CSV
  include Enumerable

  # Raised for input the grammar cannot accept (an unterminated quoted field).
  class MalformedCSVError < RuntimeError
  end

  # One parsed row when headers are in play: the fields, addressable by header
  # name as well as by index.
  class Row
    include Enumerable

    attr_reader :headers

    def initialize(headers, fields)
      @headers = headers
      @fields = fields
    end

    def fields
      @fields
    end

    def [](key)
      if key.is_a?(Integer)
        @fields[key]
      else
        i = @headers.index(key)
        i.nil? ? nil : @fields[i]
      end
    end

    def []=(key, value)
      if key.is_a?(Integer)
        @fields[key] = value
      else
        i = @headers.index(key)
        if i.nil?
          @headers << key
          @fields << value
        else
          @fields[i] = value
        end
      end
    end

    def each
      i = 0
      while i < @headers.size
        yield [@headers[i], @fields[i]]   # one pair, as CRuby's Row#each yields
        i += 1
      end
      self
    end

    def size
      @fields.size
    end

    def length
      @fields.size
    end

    def header?(name)
      @headers.include?(name)
    end

    def include?(name)
      @headers.include?(name)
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

    def to_csv
      CSV.generate_line(@fields)
    end

    def to_s
      to_csv
    end

    def ==(other)
      return false unless other.is_a?(Row)
      headers == other.headers && fields == other.fields
    end

    def inspect
      "#<CSV::Row #{to_h.inspect}>"
    end
  end

  # The rows of a headered parse, with the header list kept alongside.
  class Table
    include Enumerable

    def initialize(rows, headers)
      @rows = rows
      @headers = headers
    end

    def headers
      @headers
    end

    def each
      @rows.each { |r| yield r }
      self
    end

    def [](index)
      if index.is_a?(Integer)
        @rows[index]
      else
        @rows.map { |r| r[index] }
      end
    end

    def <<(row)
      @rows << (row.is_a?(Row) ? row : Row.new(@headers, row))
      self
    end

    def size
      @rows.size
    end

    def length
      @rows.size
    end

    def count
      @rows.size
    end

    def empty?
      @rows.empty?
    end

    def first
      @rows.first
    end

    def last
      @rows.last
    end

    def rows
      @rows
    end

    def to_a
      out = [@headers]
      @rows.each { |r| out << r.fields }
      out
    end

    def to_csv
      s = String.new
      s << CSV.generate_line(@headers)
      @rows.each { |r| s << CSV.generate_line(r.fields) }
      s
    end

    def to_s
      to_csv
    end

    def inspect
      "#<CSV::Table mode:col_or_row row_count:#{@rows.size + 1}>"
    end
  end

  # ---- parsing ----

  # Split `str` into rows of raw fields. An unquoted empty field is nil; a
  # quoted one is "". The row terminator is LF, CRLF or CR, and a newline inside
  # a quoted field belongs to the field.
  def self.split_rows(str, col_sep, quote_char, skip_blanks, liberal = false)
    rows = []
    each_raw_row(str, col_sep, quote_char, skip_blanks, liberal) { |r| rows << r }
    rows
  end

  # Yields each row of raw fields in `str` as it completes. The scan reads
  # bytes, not characters: indexing a String by character takes time in
  # proportion to the index once it holds a non-ASCII character, and a
  # delimiter matched byte for byte cannot start inside another character
  # (UTF-8 is self-synchronizing). A field is one byteslice of the input --
  # of its text, or of the inside of its quotes, with any doubled quote then
  # undoubled -- and is never appended to in place, so it stays a String the
  # compiler need not copy into a growable buffer.
  #
  # A quote opens a quoted field only at the field's start, and only a
  # col_sep or a line end may follow the quote that closes it; anything else
  # is MalformedCSVError, or under `liberal` literal text of the field.
  def self.each_raw_row(str, col_sep, quote_char, skip_blanks, liberal = false)
    n = str.bytesize
    sl = col_sep.bytesize
    sb = sl > 0 ? col_sep.getbyte(0) : -1
    # a quote_char of other than one character never opens a quoted field
    ql = quote_char.length == 1 ? quote_char.bytesize : 0
    qb = ql > 0 ? quote_char.getbyte(0) : -1
    row = []
    field = nil
    quoted = false
    started = false
    line = 1
    i = 0

    while i < n
      # up to the next delimiter: a quote, col_sep or a line end
      j = i
      while j < n
        b = str.getbyte(j)
        break if b == 10 || b == 13
        break if b == qb && (ql == 1 || bytes_at?(str, j, quote_char, ql))
        break if b == sb && (sl == 1 || bytes_at?(str, j, col_sep, sl))
        j += 1
      end
      if j > i
        piece = str.byteslice(i, j - i)
        field = field.nil? ? piece : field + piece
        started = true
      end
      i = j
      break if i >= n
      b = str.getbyte(i)

      if b == qb && (ql == 1 || bytes_at?(str, i, quote_char, ql)) && (!field.nil? || quoted)
        # a quote inside an unquoted field, or after a quoted one's close
        raise MalformedCSVError.new("Illegal quoting in line #{line}.") unless liberal
        field = field.nil? ? quote_char : field + quote_char
        i += ql
      elsif b == qb && (ql == 1 || bytes_at?(str, i, quote_char, ql))
        q0 = i
        quoted = true
        started = true
        i += ql
        # up to the quote that closes the field; a doubled quote inside stands
        # for one literal quote
        s0 = i
        doubled = false
        closed = false
        while !closed
          while i < n
            break if str.getbyte(i) == qb && (ql == 1 || bytes_at?(str, i, quote_char, ql))
            i += 1
          end
          raise MalformedCSVError.new("Unclosed quoted field") if i >= n
          if i + ql < n && bytes_at?(str, i + ql, quote_char, ql)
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
          unless b == 10 || b == 13 || (b == sb && (sl == 1 || bytes_at?(str, i, col_sep, sl)))
            raise MalformedCSVError.new("Any value after quoted field isn't allowed in line #{line}.") unless liberal
            # the field is its text as written, quotes and all
            field = str.byteslice(q0, i - q0)
            quoted = false
          end
        end
      elsif b == sb && (sl == 1 || bytes_at?(str, i, col_sep, sl))
        row << (field.nil? ? (quoted ? "" : nil) : field)
        field = nil
        quoted = false
        started = true
        i += sl
      else
        # a line end: LF, CRLF or CR
        row << (field.nil? ? (quoted ? "" : nil) : field) if started
        yield row unless skip_blanks && row.empty?
        row = []
        field = nil
        quoted = false
        started = false
        line += 1
        i += (b == 13 && i + 1 < n && str.getbyte(i + 1) == 10) ? 2 : 1
      end
    end

    row << (field.nil? ? (quoted ? "" : nil) : field) if started
    yield row unless row.empty?
    nil
  end

  # Whether the bytes of `pat` (pl of them) start at byte i of `str`.
  def self.bytes_at?(str, i, pat, pl)
    return false if i + pl > str.bytesize
    k = 0
    while k < pl
      return false if str.getbyte(i + k) != pat.getbyte(k)
      k += 1
    end
    true
  end

  # :numeric / :integer / :float on one field: what Integer() or Float()
  # accepts (" 7", "0x10", "1_000"), as CRuby's converters read it.
  def self.convert_field(value, converters)
    return value if value.nil? || converters.nil?
    if converters == :integer || converters == :numeric
      i = Integer(value, exception: false)
      return i unless i.nil?
    end
    if converters == :float || converters == :numeric
      f = Float(value, exception: false)
      return f unless f.nil?
    end
    value
  end

  def self.convert_row(fields, converters)
    return fields if converters.nil?
    fields.map { |f| convert_field(f, converters) }
  end

  def self.parse_header_list(headers, col_sep, quote_char)
    return headers if headers.is_a?(Array)
    return parse_line(headers, col_sep: col_sep, quote_char: quote_char) if headers.is_a?(String)
    nil
  end

  # CSV.parse(str) -> rows; with headers: a CSV::Table. A block is handed each
  # row (or CSV::Row) and the call answers nil, as CRuby does.
  def self.parse(str, col_sep: ",", quote_char: "\"", headers: false,
                 skip_blanks: false, converters: nil, liberal_parsing: false)
    raw = split_rows(str, col_sep, quote_char, skip_blanks, liberal_parsing)

    hdrs = parse_header_list(headers, col_sep, quote_char)
    infer = headers == true || headers == :first_row || (headers.is_a?(String) && hdrs.nil?)
    body = []
    if infer
      hdrs = raw.empty? ? [] : raw[0]
      i = 1
      while i < raw.size
        body << raw[i]
        i += 1
      end
    else
      body = raw
    end

    if hdrs.nil?
      if block_given?
        body.each { |r| yield convert_row(r, converters) }
        return nil
      end
      return body.map { |r| convert_row(r, converters) }
    end

    rows = body.map { |r| Row.new(hdrs, convert_row(r, converters)) }
    if block_given?
      rows.each { |r| yield r }
      return nil
    end
    Table.new(rows, hdrs)
  end

  # The first row of `str`, or nil when it holds none. The rest of `str` is
  # not parsed, as in CRuby.
  def self.parse_line(str, col_sep: ",", quote_char: "\"", headers: false,
                      skip_blanks: false, converters: nil, liberal_parsing: false)
    explicit = parse_header_list(headers, col_sep, quote_char)
    infer = headers == true || headers == :first_row || (headers.is_a?(String) && explicit.nil?)
    if infer
      hdrs = nil
      data = nil
      each_raw_row(str, col_sep, quote_char, skip_blanks, liberal_parsing) do |r|
        if hdrs.nil?
          hdrs = r
        else
          data = r
          break
        end
      end
      return nil if data.nil?
      return Row.new(hdrs, convert_row(data, converters))
    end
    row = nil
    each_raw_row(str, col_sep, quote_char, skip_blanks, liberal_parsing) do |r|
      row = r
      break
    end
    return nil if row.nil?
    return Row.new(explicit, convert_row(row, converters)) unless explicit.nil?
    convert_row(row, converters)
  end

  def self.read(path, col_sep: ",", quote_char: "\"", headers: false,
                skip_blanks: false, converters: nil, liberal_parsing: false)
    parse(File.read(path), col_sep: col_sep, quote_char: quote_char,
          headers: headers, skip_blanks: skip_blanks, converters: converters,
          liberal_parsing: liberal_parsing)
  end

  def self.readlines(path, col_sep: ",", quote_char: "\"", headers: false,
                     skip_blanks: false, converters: nil, liberal_parsing: false)
    read(path, col_sep: col_sep, quote_char: quote_char, headers: headers,
         skip_blanks: skip_blanks, converters: converters,
         liberal_parsing: liberal_parsing)
  end

  # CSV.foreach(path) { |row| ... } -- the rows of a file, one at a time. The
  # file is read a line at a time, so only the current record is in memory. A
  # record ends at the first line end with an even count of quote_char before
  # it: every quote_char opens or closes a quoted field (a doubled one inside
  # does both), so an odd count means a quoted field runs on into the next line.
  def self.foreach(path, col_sep: ",", quote_char: "\"", headers: false,
                   skip_blanks: false, converters: nil, liberal_parsing: false)
    hdrs = parse_header_list(headers, col_sep, quote_char)
    want_hdrs = headers == true || headers == :first_row || (headers.is_a?(String) && hdrs.nil?)
    each_file_record(path, col_sep, quote_char, liberal_parsing) do |rec|
      each_raw_row(rec, col_sep, quote_char, skip_blanks, liberal_parsing) do |r|
        if want_hdrs
          hdrs = r
          want_hdrs = false
        elsif hdrs.nil?
          yield convert_row(r, converters)
        else
          yield Row.new(hdrs, convert_row(r, converters))
        end
      end
    end
    nil
  end

  # Yields the file at `path` in pieces that each end where a row does. A
  # col_sep holding a LF makes a line end no row end, so that file is one piece,
  # as is one read with liberal parsing, where a quote may stand for itself.
  def self.each_file_record(path, col_sep, quote_char, liberal = false)
    if liberal || col_sep.include?("\n")
      yield File.read(path)
      return nil
    end
    quoting = quote_char.length == 1
    # the lines of a record a quoted field carries across line ends
    held = []
    open_quotes = 0
    File.foreach(path) do |line|
      open_quotes += line.count(quote_char) if quoting
      if open_quotes.odd?
        held << line
      elsif held.empty?
        yield line
      else
        held << line
        yield held.join
        held.clear
        open_quotes = 0
      end
    end
    # the file ended inside a quoted field
    raise MalformedCSVError.new("Unclosed quoted field") unless held.empty?
    nil
  end

  # ---- generating ----

  def self.quote_field(value, col_sep, quote_char, force_quotes, quote_empty)
    return "" if value.nil? && !force_quotes
    s = value.nil? ? "" : value.to_s
    need = force_quotes ||
           s.include?(col_sep) || s.include?(quote_char) ||
           s.include?("\n") || s.include?("\r") ||
           (s.empty? && quote_empty)
    return s unless need
    quote_char + s.gsub(quote_char, quote_char + quote_char) + quote_char
  end

  # One CSV line (with its row separator) for `row`.
  def self.generate_line(row, col_sep: ",", quote_char: "\"", row_sep: "\n",
                         force_quotes: false, quote_empty: true)
    fields = row.is_a?(Row) ? row.fields : row
    out = String.new
    i = 0
    while i < fields.size
      out << col_sep if i > 0
      out << quote_field(fields[i], col_sep, quote_char, force_quotes, quote_empty)
      i += 1
    end
    out << row_sep
    out
  end

  # CSV.generate { |csv| csv << row } -- the accumulated string.
  def self.generate(str = "", col_sep: ",", quote_char: "\"", row_sep: "\n",
                    force_quotes: false, quote_empty: true,
                    headers: false, write_headers: nil)
    csv = new(String.new(str), col_sep: col_sep, quote_char: quote_char,
              row_sep: row_sep, force_quotes: force_quotes, quote_empty: quote_empty,
              headers: headers, write_headers: write_headers)
    yield csv
    # the rows go onto the String handed in, which the call answers
    return csv.string if str.frozen?
    str.replace(csv.string)
  end

  # CSV.open(path, "w") { |csv| csv << row } / CSV.open(path) { |csv| csv.each }
  def self.open(path, mode = "r", col_sep: ",", quote_char: "\"", row_sep: "\n",
                force_quotes: false, quote_empty: true, headers: false,
                write_headers: nil, skip_blanks: false, converters: nil,
                liberal_parsing: false)
    reading = mode.start_with?("r")
    data = reading ? File.read(path) : String.new
    csv = new(data, col_sep: col_sep, quote_char: quote_char,
              row_sep: row_sep, force_quotes: force_quotes, quote_empty: quote_empty,
              headers: headers, write_headers: reading ? nil : write_headers,
              skip_blanks: skip_blanks, converters: converters,
              liberal_parsing: liberal_parsing)
    result = yield csv
    File.write(path, csv.string) unless reading
    result
  end

  # ---- instance ----

  # A reader over `data` (a String), and a writer accumulating into it.
  def initialize(data = "", col_sep: ",", quote_char: "\"", row_sep: "\n",
                 force_quotes: false, quote_empty: true, headers: false,
                 write_headers: nil, skip_blanks: false, converters: nil,
                 liberal_parsing: false)
    @string = String.new(data)
    @liberal_parsing = liberal_parsing
    @col_sep = col_sep
    @quote_char = quote_char
    @row_sep = row_sep
    @force_quotes = force_quotes
    @quote_empty = quote_empty
    @write_headers = write_headers
    @infer_headers = false
    if headers.is_a?(String)
      parsed = CSV.parse_line(headers, col_sep: col_sep, quote_char: quote_char)
      if parsed.nil?
        @headers = headers
        @read_headers = nil
        @write_header_list = nil
        @infer_headers = true
      else
        @headers = parsed
        @read_headers = parsed
        @write_header_list = parsed
      end
    elsif headers.is_a?(Array)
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
    @converters = converters
    @rows = nil
    @pos = 0
    if @write_headers && !@write_header_list.nil?
      @string << CSV.generate_line(@write_header_list, col_sep: @col_sep, quote_char: @quote_char,
                                   row_sep: @row_sep, force_quotes: @force_quotes,
                                   quote_empty: @quote_empty)
    end
  end

  def string
    @string
  end

  def col_sep
    @col_sep
  end

  def quote_char
    @quote_char
  end

  def headers
    return nil unless @headers
    @write_header_list || @read_headers || @headers
  end

  def write_headers?
    @write_headers
  end

  def liberal_parsing?
    @liberal_parsing ? true : false
  end

  def rows
    if @rows.nil?
      raw = CSV.split_rows(@string, @col_sep, @quote_char, @skip_blanks, @liberal_parsing)
      if @infer_headers
        if raw.empty?
          @rows = []
        else
          hdrs = raw[0]
          @read_headers = hdrs
          out = []
          i = 1
          while i < raw.size
            out << CSV::Row.new(hdrs, CSV.convert_row(raw[i], @converters))
            i += 1
          end
          @rows = out
        end
      elsif !@read_headers.nil?
        @rows = raw.map { |r| CSV::Row.new(@read_headers, CSV.convert_row(r, @converters)) }
      else
        @rows = raw.map { |r| CSV.convert_row(r, @converters) }
      end
    end
    @rows
  end

  def shift
    rs = rows
    return nil if @pos >= rs.size
    r = rs[@pos]
    @pos += 1
    r
  end

  def gets
    shift
  end

  def readline
    shift
  end

  # The reader is a stream: #each and #read start where the last #shift left
  # off and consume what they hand back, as CRuby's do.
  def each
    rs = rows
    while @pos < rs.size
      r = rs[@pos]
      @pos += 1
      yield r
    end
    self
  end

  def read
    rs = rows
    out = []
    while @pos < rs.size
      out << rs[@pos]
      @pos += 1
    end
    out
  end

  def readlines
    read
  end

  def to_a
    read
  end

  def rewind
    @pos = 0
    self
  end

  def <<(row)
    if row.is_a?(Hash)
      if @write_header_list.nil?
        raise NoMethodError.new("undefined method 'collect' for nil")
      end
      fields = @write_header_list.map { |h| row[h] }
      @string << CSV.generate_line(fields, col_sep: @col_sep, quote_char: @quote_char,
                                   row_sep: @row_sep, force_quotes: @force_quotes,
                                   quote_empty: @quote_empty)
    else
      if @write_header_list.nil? && (@headers == true || @headers.is_a?(String))
        fields = row.is_a?(Row) ? row.fields.dup : row
        @write_header_list = fields if fields.is_a?(Array)
      end
      @string << CSV.generate_line(row, col_sep: @col_sep, quote_char: @quote_char,
                                   row_sep: @row_sep, force_quotes: @force_quotes,
                                   quote_empty: @quote_empty)
    end
    @rows = nil
    self
  end

  def add_row(row)
    self << row
  end

  def puts(row)
    self << row
  end
end

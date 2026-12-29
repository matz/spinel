# Minimal TOML reader for spin (M0). Covers the spin.toml subset: [tables],
# key = "string", key = { k = "v", ... } inline tables, and comments. This
# ships inside spin for bootstrap and graduates to the stdlib `toml` feature
# later (docs/spin.md §7). Storage is deliberately string->string only.

class TomlDoc
  def initialize
    @vals = { "" => "" }    # "table\x01key" => plain string value
    @inline = { "" => "" }  # "table\x01key\x01ik" => inline-table member
    @keys = { "" => "" }    # "table" => newline-joined key list
    @counts = { "" => 0 }   # "[[base]]" occurrence count; entries live at array_table(base, i)
  end

  def self.parse(text)
    doc = TomlDoc.new
    doc.parse_text(text)
    doc
  end

  def parse_text(text)
    table = ""
    text.split("\n").each do |line0|
      line = strip_comment(line0).strip
      next if line == ""
      if line.start_with?("[[") && line.end_with?("]]")
        base = line[2..-3].strip
        n = @counts.key?(base) ? @counts[base] : 0
        @counts[base] = n + 1
        table = array_table(base, n)
        next
      end
      if line.start_with?("[") && line.end_with?("]")
        table = line[1..-2].strip
        next
      end
      eq = line.index("=")
      next if eq.nil?
      key = line[0..(eq - 1)].strip
      val = line[(eq + 1)..-1].strip
      remember(table, key, val)
    end
  end

  def strip_comment(line)
    out = ""
    in_str = false
    line.each_char do |ch|
      in_str = !in_str if ch == "\""
      break if ch == "#" && !in_str
      out += ch
    end
    out
  end

  def remember(table, key, val)
    have = @keys.key?(table) ? @keys[table] : ""
    @keys[table] = have == "" ? key : (have + "\n" + key)
    if val.start_with?("{") && val.end_with?("}")
      inner = val[1..-2]
      split_top(inner).split("\x02").each do |pair|
        peq = pair.index("=")
        next if peq.nil?
        ik = pair[0..(peq - 1)].strip
        iv = pair[(peq + 1)..-1].strip
        # an array member keeps its bracket text (inline_array parses it);
        # a plain member unquotes as before
        iv = unquote(iv) unless iv.start_with?("[")
        @inline[table + "\x01" + key + "\x01" + ik] = iv
      end
      @vals[table + "\x01" + key] = ""
    else
      @vals[table + "\x01" + key] = unquote(val)
    end
  end

  # Split inline-table members on top-level commas only, so an array value
  # (`features = ["a", "b"]`) survives as one member. Returns the pieces
  # \x02-packed (a String[] would go poly downstream).
  def split_top(inner)
    out = ""
    depth = 0
    in_str = false
    piece = ""
    inner.each_char do |ch|
      in_str = !in_str if ch == "\""
      depth += 1 if ch == "[" && !in_str
      depth -= 1 if ch == "]" && !in_str
      if ch == "," && depth == 0 && !in_str
        out += "\x02" unless out == "" && piece == ""
        out += piece
        piece = ""
      else
        piece += ch
      end
    end
    out += "\x02" unless out == "" || piece == ""
    out + piece
  end

  def unquote(s)
    return s[1..-2] if s.length >= 2 && s.start_with?("\"") && s.end_with?("\"")
    s
  end

  # plain value, "" when absent (or when the value is an inline table)
  def get(table, key)
    k = table + "\x01" + key
    return "" unless @vals.key?(k)
    @vals[k]
  end

  # `key = ["a", "b"]` string-array value -> newline-packed string ("" when
  # absent or not an array). Raw array text passes through remember/unquote
  # untouched (it neither starts with `{` nor is a bare quoted string), so
  # the bracket text is intact here. Newline packing over a String[] return
  # keeps the value monomorphic for spinel (house style, cf. dep_srcs).
  def get_array(table, key)
    array_text(get(table, key))
  end

  # inline-table member holding an array (`dep = { features = ["a"] }`),
  # newline-packed; "" when absent or not an array
  def inline_array(table, key, ik)
    array_text(get_inline(table, key, ik))
  end

  def array_text(raw)
    return "" unless raw.start_with?("[") && raw.end_with?("]")
    out = ""
    raw[1..-2].split(",").each do |part|
      v = unquote(part.strip)
      next if v == ""
      out += "\n" unless out == ""
      out += v
    end
    out
  end

  # inline-table member, "" when absent
  def get_inline(table, key, ik)
    k = table + "\x01" + key + "\x01" + ik
    return "" unless @inline.key?(k)
    @inline[k]
  end

  # number of [[base]] entries; each lives at array_table(base, i)
  def array_len(base)
    @counts.key?(base) ? @counts[base] : 0
  end

  # internal key for the i-th [[base]] entry, distinct from plain [base.<i>] tables
  def array_table(base, i)
    base + "\x03" + i.to_s
  end

  # base name when table came from [[base]], "" for a plain [table]
  def array_base(table)
    sep = table.index("\x03")
    return "" if sep.nil? || sep == 0
    table[0..(sep - 1)]
  end

  def table_keys(table)
    return [] unless @keys.key?(table)
    joined = @keys[table]
    return [] if joined == ""
    joined.split("\n")
  end

  # the tables that set a key, "" (the keys ahead of the first table)
  # included; a [[base]] entry uses array_table(base, i)
  def table_names
    names = []
    @keys.each_key do |table|
      names.push(table) if @keys[table] != ""
    end
    names.sort
  end

  def tables(prefix)
    names = []
    @keys.each_key do |table|
      names.push(table) if table.start_with?(prefix + ".")
    end
    names.sort
  end
end

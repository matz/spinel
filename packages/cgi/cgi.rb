# Spinel bundled `cgi` -- the escape and unescape surface, in plain Ruby.
#
# WHAT `require "cgi"` DEFINES IS NOT THE CGI CLASS, and has not been
# since CRuby split the library: on Ruby 4.0 the feature answers with
# `escape`, `unescape`, `escapeHTML`, `unescapeHTML`,
# `escapeURIComponent`, `unescapeURIComponent`, their snake_case
# aliases and `h`, `escapeElement` and `unescapeElement`, and nothing
# else. The request/response object, and `CGI.parse` with it, moved to
# `cgi/core`. So this package is not a subset of the library chosen to
# fit a compiler -- it IS the feature.
#
# `escapeElement` and `unescapeElement` are CRuby's own: the pattern
# built from the tag names is the method, and Spinel compiles it the
# same way.
#
# An unescape names its result in the encoding given (UTF-8 by default,
# CRuby's accept_charset); Spinel's Strings are UTF-8 or binary, so
# another encoding is refused where the String is made.
#
# EVERY RULE BELOW IS CRuby'S, READ OFF CRuby. The unreserved set is
# the 66 bytes `CGI.escape` returns unchanged (`-.0-9A-Z_a-z~`, which
# `escapeURIComponent` keeps too -- the two differ only in the space);
# a percent escape is uppercase and per BYTE, so a multi-byte character
# becomes several; an unescape reads either case and leaves a truncated
# or non-hex `%` alone; and an entity that is not one of the five
# names, or whose number is not a codepoint, is passed through as it
# was written.
class CGI
  # The bytes CGI.escape returns unchanged. A 256-entry table would
  # read the same and cost a load-time array; the ranges are four
  # comparisons.
  def self.unreserved_byte?(b)
    return true if b >= 0x30 && b <= 0x39   # 0-9
    return true if b >= 0x41 && b <= 0x5A   # A-Z
    return true if b >= 0x61 && b <= 0x7A   # a-z
    b == 0x2D || b == 0x2E || b == 0x5F || b == 0x7E   # - . _ ~
  end

  HEX_DIGITS = "0123456789ABCDEF"

  # The two escapes differ in one byte: form encoding writes a space as
  # "+", the URI-component one percent-escapes it like anything else.
  def self.percent_escape(string, space_as_plus)
    out = +""
    i = 0
    n = string.bytesize
    while i < n
      b = string.getbyte(i)
      if unreserved_byte?(b)
        out << b.chr
      elsif b == 0x20 && space_as_plus
        out << "+"
      else
        out << "%" << HEX_DIGITS[b >> 4] << HEX_DIGITS[b & 0x0F]
      end
      i += 1
    end
    out
  end

  # The String an argument converts to, as CRuby's implicit conversion
  # takes it: a String, or anything with #to_str, private or not.
  def self.string_arg(value)
    case value
    when String then return value
    when nil, true, false then raise TypeError, "no implicit conversion of #{value.inspect} into String"
    end
    unless value.respond_to?(:to_str, true)
      raise TypeError, "no implicit conversion of #{value.class} into String"
    end
    converted = value.__send__(:to_str)
    return converted if converted.is_a?(String)
    raise TypeError, "can't convert #{value.class} to String (#{value.class}#to_str gives #{converted.class})"
  end

  def self.escape(string)
    percent_escape(string_arg(string), true)
  end

  def self.escapeURIComponent(string)
    percent_escape(string_arg(string), false)
  end

  def self.escape_uri_component(string)
    percent_escape(string_arg(string), false)
  end

  # -1 where the byte is not a hex digit, which is how a "%" that does
  # not begin an escape is recognised without looking twice.
  def self.hex_value(b)
    return b - 0x30 if b >= 0x30 && b <= 0x39
    return b - 0x41 + 10 if b >= 0x41 && b <= 0x46
    return b - 0x61 + 10 if b >= 0x61 && b <= 0x66
    -1
  end

  def self.percent_unescape(string, plus_as_space, enc)
    out = +""
    i = 0
    n = string.bytesize
    while i < n
      b = string.getbyte(i)
      # A "%" needs two more bytes AND both of them hex. "100%" and
      # "%zz" are not escapes and CRuby leaves them where they are;
      # "%%41" is the same rule applied twice, and answers "%A".
      if b == 0x25 && i + 2 < n
        hi = hex_value(string.getbyte(i + 1))
        lo = hex_value(string.getbyte(i + 2))
        if hi >= 0 && lo >= 0
          out << (hi * 16 + lo).chr
          i += 3
          next
        end
      end
      if b == 0x2B && plus_as_space
        out << " "
      else
        out << b.chr
      end
      i += 1
    end
    # The bytes went in one `Integer#chr` at a time, and a byte past 0x7F
    # is ASCII-8BIT, so the result is binary until it is named. CRuby
    # names it in the encoding asked for (UTF-8, its accept_charset, by
    # default), and keeps the argument's encoding where the bytes are not
    # valid in it.
    out.force_encoding(enc)
    out.valid_encoding? ? out : out.force_encoding(string.encoding)
  end

  def self.unescape(string, encoding = Encoding::UTF_8)
    percent_unescape(string_arg(string), true, Encoding.find(encoding))
  end

  def self.unescapeURIComponent(string, encoding = Encoding::UTF_8)
    percent_unescape(string_arg(string), false, Encoding.find(encoding))
  end

  def self.unescape_uri_component(string, encoding = Encoding::UTF_8)
    percent_unescape(string_arg(string), false, Encoding.find(encoding))
  end

  # The five CRuby writes. `'` is `&#39;` and not `&apos;` -- the named
  # form is not in HTML 4, which is the grammar CRuby escapes to, and
  # the numeric one is read by everything. Implemented in lib/sp_str.c.
  module Native
    native_func :html_escape, [:string], :string, "sp_str_html_escape"
  end

  def self.escapeHTML(string)
    Native.html_escape(string_arg(string))
  end

  def self.escape_html(string)
    Native.html_escape(string_arg(string))
  end

  def self.h(string)
    Native.html_escape(string_arg(string))
  end

  # A codepoint as UTF-8 bytes. `Integer#chr` takes no encoding here, so
  # the four ranges are written out; they are RFC 3629's.
  def self.utf8_append(out, cp)
    if cp < 0x80
      out << cp.chr
    elsif cp < 0x800
      out << (0xC0 | (cp >> 6)).chr
      out << (0x80 | (cp & 0x3F)).chr
    elsif cp < 0x10000
      out << (0xE0 | (cp >> 12)).chr
      out << (0x80 | ((cp >> 6) & 0x3F)).chr
      out << (0x80 | (cp & 0x3F)).chr
    else
      out << (0xF0 | (cp >> 18)).chr
      out << (0x80 | ((cp >> 12) & 0x3F)).chr
      out << (0x80 | ((cp >> 6) & 0x3F)).chr
      out << (0x80 | (cp & 0x3F)).chr
    end
    # each byte past 0x7F went in as ASCII-8BIT; the whole is UTF-8
    out.force_encoding(Encoding::UTF_8)
  end

  def self.decode_named_entity(string, pos, len)
    if len == 2
      b0 = string.getbyte(pos)
      b1 = string.getbyte(pos + 1)
      return "<" if b0 == 108 && b1 == 116
      return ">" if b0 == 103 && b1 == 116
    elsif len == 3
      return "&" if string.getbyte(pos) == 97 && string.getbyte(pos + 1) == 109 && string.getbyte(pos + 2) == 112
    elsif len == 4
      b0 = string.getbyte(pos)
      b1 = string.getbyte(pos + 1)
      b2 = string.getbyte(pos + 2)
      b3 = string.getbyte(pos + 3)
      return "\"" if b0 == 113 && b1 == 117 && b2 == 111 && b3 == 116
      return "'" if b0 == 97 && b1 == 112 && b2 == 111 && b3 == 115
    end
    nil
  end

  def self.unescapeHTML(string)
    string = string_arg(string)
    out = (+"").force_encoding(string.encoding)
    # The numbers below this name a character: in a binary String only the
    # ASCII ones do, and the last codepoint is left as written, as CRuby's
    # extension leaves it.
    limit_cp = string.encoding == Encoding::BINARY ? 0x80 : 0x10FFFF
    n = string.bytesize
    start = 0
    i = 0
    while i < n
      if string.getbyte(i) != 38
        i += 1
        next
      end
      j = i + 1
      if j < n && string.getbyte(j) == 35
        k = j + 1
        hex = false
        if k < n
          xb = string.getbyte(k)
          if xb == 120 || xb == 88
            hex = true
            k += 1
          end
        end
        dstart = k
        cp = 0
        valid = true
        while k < n
          b = string.getbyte(k)
          break if b == 59
          v = hex_value(b)
          if v < 0 || (!hex && v > 9)
            valid = false
            break
          end
          cp = cp * (hex ? 16 : 10) + v
          if cp >= limit_cp
            valid = false
            break
          end
          k += 1
        end
        if valid && k > dstart && k < n && string.getbyte(k) == 59
          out << string.byteslice(start, i - start) if i > start
          if cp < 0x80
            out << cp.chr
          else
            out << utf8_append(+"", cp)
          end
          i = k + 1
          start = i
          next
        end
        i += 1
        next
      end
      semi = -1
      limit = i + 5
      limit = n - 1 if limit >= n
      while j <= limit
        if string.getbyte(j) == 59
          semi = j
          break
        end
        j += 1
      end
      if semi >= 0
        decoded = decode_named_entity(string, i + 1, semi - i - 1)
        unless decoded.nil?
          out << string.byteslice(start, i - start) if i > start
          out << decoded
          i = semi + 1
          start = i
          next
        end
      end
      i += 1
    end
    if start == 0
      out << string
    elsif start < n
      out << string.byteslice(start, n - start)
    end
    out
  end

  def self.unescape_html(string)
    unescapeHTML(string)
  end

  # Escape the elements named (a list, or one Array of them) and leave the
  # rest of the markup alone -- CRuby's definition, pattern and all.
  def self.escapeElement(string, *elements)
    elements = elements[0] if elements[0].kind_of?(Array)
    return string if elements.empty?
    string.gsub(/<\/?(?:#{elements.join("|")})(?!\w)(?:.)*?>/i) do
      CGI.escapeHTML($&)
    end
  end

  def self.unescapeElement(string, *elements)
    elements = elements[0] if elements[0].kind_of?(Array)
    return string if elements.empty?
    string.gsub(/&lt;\/?(?:#{elements.join("|")})(?!\w)(?:.)*?&gt;/i) do
      CGI.unescapeHTML($&)
    end
  end

  def self.escape_element(string, *elements)
    escapeElement(string, *elements)
  end

  def self.unescape_element(string, *elements)
    unescapeElement(string, *elements)
  end

  # The functions as a mixin, which a class or a helper module includes to
  # call them bare (`include CGI::Escape`).
  module Escape
    def escape(string) = CGI.escape(string)
    def escapeURIComponent(string) = CGI.escapeURIComponent(string)
    def escape_uri_component(string) = CGI.escape_uri_component(string)
    def escapeHTML(string) = CGI.escapeHTML(string)
    def escape_html(string) = CGI.escape_html(string)
    def h(string) = CGI.h(string)
    def unescapeHTML(string) = CGI.unescapeHTML(string)
    def unescape_html(string) = CGI.unescape_html(string)
    def unescape(string, encoding = Encoding::UTF_8) = CGI.unescape(string, encoding)
    def unescapeURIComponent(string, encoding = Encoding::UTF_8) = CGI.unescapeURIComponent(string, encoding)
    def unescape_uri_component(string, encoding = Encoding::UTF_8) = CGI.unescape_uri_component(string, encoding)
    def escapeElement(string, *elements) = CGI.escapeElement(string, *elements)
    def unescapeElement(string, *elements) = CGI.unescapeElement(string, *elements)
    def escape_element(string, *elements) = CGI.escape_element(string, *elements)
    def unescape_element(string, *elements) = CGI.unescape_element(string, *elements)
  end
end

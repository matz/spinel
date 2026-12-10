# Spinel bundled `cgi` -- the escape and unescape surface, in plain Ruby.
#
# WHAT `require "cgi"` DEFINES IS NOT THE CGI CLASS, and has not been
# since CRuby split the library: on Ruby 4.0 the feature answers with
# `escape`, `unescape`, `escapeHTML`, `unescapeHTML`,
# `escapeURIComponent`, `unescapeURIComponent`, their snake_case
# aliases and `h`, and nothing else. The request/response object, and
# `CGI.parse` with it, moved to `cgi/core`. So this package is not a
# subset of the library chosen to fit a compiler -- it IS the feature,
# minus the two methods named below.
#
# `escapeElement` and `unescapeElement` are the two left out. They take
# a list of tag names, build a pattern from it and escape everything
# but those elements; the pattern is the method, and writing it without
# one would be a different function wearing the name. Nothing here
# needs them, and a caller that does is better served by the refusal
# than by an approximation.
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

  def self.escape(string)
    percent_escape(string, true)
  end

  def self.escapeURIComponent(string)
    percent_escape(string, false)
  end

  def self.escape_uri_component(string)
    percent_escape(string, false)
  end

  # -1 where the byte is not a hex digit, which is how a "%" that does
  # not begin an escape is recognised without looking twice.
  def self.hex_value(b)
    return b - 0x30 if b >= 0x30 && b <= 0x39
    return b - 0x41 + 10 if b >= 0x41 && b <= 0x46
    return b - 0x61 + 10 if b >= 0x61 && b <= 0x66
    -1
  end

  def self.percent_unescape(string, plus_as_space)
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
    # names it UTF-8 (its default accept_charset), and keeps the
    # argument's encoding where the bytes are not valid UTF-8.
    out.force_encoding(Encoding::UTF_8)
    out.valid_encoding? ? out : out.force_encoding(string.encoding)
  end

  def self.unescape(string)
    percent_unescape(string, true)
  end

  def self.unescapeURIComponent(string)
    percent_unescape(string, false)
  end

  def self.unescape_uri_component(string)
    percent_unescape(string, false)
  end

  # The five CRuby writes. `'` is `&#39;` and not `&apos;` -- the named
  # form is not in HTML 4, which is the grammar CRuby escapes to, and
  # the numeric one is read by everything.
  def self.escapeHTML(string)
    out = +""
    n = string.bytesize
    start = 0
    i = 0
    while i < n
      b = string.getbyte(i)
      if b == 38 || b == 34 || b == 60 || b == 62 || b == 39
        out << string.byteslice(start, i - start) if i > start
        if b == 38
          out << "&amp;"
        elsif b == 34
          out << "&quot;"
        elsif b == 60
          out << "&lt;"
        elsif b == 62
          out << "&gt;"
        else
          out << "&#39;"
        end
        start = i + 1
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

  def self.escape_html(string)
    escapeHTML(string)
  end

  def self.h(string)
    escapeHTML(string)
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
    out = +""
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
          if cp > 0x10FFFF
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
end

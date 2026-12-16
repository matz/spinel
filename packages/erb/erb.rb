# Spinel lib: erb
#
# The part of ERB an AOT program can run: a template whose Ruby is only
# `<%= name %>`, rendered by result_with_hash from the Hash it is handed,
# as CRuby's ERB renders it (the name is a local the Hash binds). Comment
# tags (`<%# %>`), empty tags, the literal `<%%`, and trim_mode "-" (`<%-`
# strips the indentation before a tag that starts its line, `-%>` the
# newline after it) are handled. Any other code in a tag needs eval, which
# a compiled program does not have: it raises NotImplementedError naming
# the tag, where the placeholder this replaces answered the template
# unrendered. So does a trim_mode other than "-". A template with no tag
# is its own result, through result and run too, and ERB::Util's escapes
# need no eval and answer as CRuby's.
class ERB
  def initialize(input, trim_mode: nil, eoutvar: "_erbout")
    @input = input
    # Only "-" is supported; "<>", ">" and "%" change the output in
    # ways this renderer does not reproduce.
    unless trim_mode.nil? || trim_mode == "-"
      raise NotImplementedError, "ERB trim_mode #{trim_mode.inspect}: only \"-\" is supported"
    end
    @trim = trim_mode == "-"
    @filename = ""
    @lineno = 0
  end

  attr_reader :filename
  attr_accessor :lineno

  def filename=(name)
    @filename = name
  end

  def src
    raise NotImplementedError, "ERB#src: a compiled program has no Ruby source to show"
  end

  def result(_binding = nil)
    raise NotImplementedError, "ERB#result needs eval; render with result_with_hash" if @input.include?("<%")
    @input
  end

  def run(b = nil)
    print result(b)
    nil
  end

  def result_with_hash(vars)
    s = @input
    out = (+"").force_encoding(s.encoding)
    # Every delimiter the scan looks for (`<%`, `%>`, `-`, the newline
    # trims) is ASCII, and a UTF-8 continuation byte is never an ASCII
    # byte, so the scan runs on byte offsets: a character offset would
    # rescan the template from its start at every tag, which renders a
    # non-ASCII template in quadratic time. Each offset the scan stops
    # at sits just past an ASCII delimiter, a character boundary. A
    # template that is not valid in its encoding is scanned as binary,
    # so a stray continuation byte after a delimiter is text to copy,
    # as CRuby renders it, and not an offset byteindex refuses.
    restore_enc = !s.valid_encoding?
    scan = restore_enc ? s.dup.force_encoding(Encoding::BINARY) : s
    i = 0
    n = scan.bytesize
    while i < n
      open = scan.byteindex("<%", i)
      if open.nil?
        chunk = scan.byteslice(i, n - i)
        chunk.force_encoding(s.encoding) if restore_enc
        out << chunk
        break
      end
      # `<%%` is a literal `<%`
      if scan.getbyte(open + 2) == 37 # "%"
        chunk = scan.byteslice(i, open - i)
        chunk.force_encoding(s.encoding) if restore_enc
        out << chunk << "<%"
        i = open + 3
        next
      end
      text = scan.byteslice(i, open - i)
      inner_start = open + 2
      strip_left = @trim && scan.getbyte(inner_start) == 45 # "-"
      inner_start += 1 if strip_left
      # `<%-`: the indentation before the tag goes, when only
      # indentation precedes it on its line
      if strip_left
        line_start = text.byterindex("\n")
        indent = line_start.nil? ? text : text.byteslice(line_start + 1, text.bytesize - line_start - 1)
        if indent.match?(/\A[ \t]*\z/) && (line_start || i == 0 || scan.getbyte(i - 1) == 10) # "\n"
          text = text.byteslice(0, text.bytesize - indent.bytesize)
        end
      end
      text.force_encoding(s.encoding) if restore_enc
      out << text
      close = scan.byteindex("%>", inner_start)
      raise SyntaxError, "#{@filename}: unterminated ERB tag" if close.nil?
      body = scan.byteslice(inner_start, close - inner_start)
      i = close + 2
      # `-%>`: the newline after the tag goes
      if @trim && body.end_with?("-")
        body = body.byteslice(0, body.bytesize - 1)
        if scan.byteslice(i, 2) == "\r\n"
          i += 2
        elsif scan.getbyte(i) == 10 # "\n"
          i += 1
        end
      end
      if body.strip.empty?
        next
      elsif strip_left && body.start_with?("=")
        raise SyntaxError, "ERB tag <%-#{body}%>: `<%-=` is not a tag"
      elsif strip_left && body.start_with?("#")
        # CRuby compiles `<%-#` as a Ruby comment, which can swallow the
        # text after the tag
        raise NotImplementedError, "ERB tag <%-#{body}%> is Ruby code, not a comment tag"
      elsif body.start_with?("#")
        next
      elsif body.start_with?("=")
        name = body[1, body.length - 1].strip
        unless name.match?(/\A[a-z_][a-zA-Z0-9_]*\z/)
          raise NotImplementedError, "ERB tag <%#{body}%> needs eval; a compiled program renders <%= name %> from result_with_hash only"
        end
        if vars.key?(name.to_sym)
          out << vars[name.to_sym].to_s
        elsif vars.key?(name)
          out << vars[name].to_s
        else
          raise NameError, "undefined local variable or method '#{name}' for an instance of ERB"
        end
      else
        raise NotImplementedError, "ERB tag <%#{body}%> needs eval; a compiled program renders <%= name %> from result_with_hash only"
      end
    end
    out
  end

  # ERB::Escape, as `require "erb/escape"` gives it: html_escape alone,
  # which erubi and roda's erb_h take with
  # `define_method(:h, ERB::Escape.instance_method(:html_escape))`.
  module Escape
    def html_escape(s)
      Util.html_escape(s)
    end
    module_function :html_escape
  end

  module Util
    HTML_ESCAPE = { "&" => "&amp;", "<" => "&lt;", ">" => "&gt;", "\"" => "&quot;", "'" => "&#39;" }
    HEX_DIGITS = "0123456789ABCDEF"

    # The five bytes CRuby escapes are ASCII, so the scan is per byte
    # and the text between escapes is copied in one slice, where a
    # regexp gsub with a block allocates per match. The result keeps
    # the argument's encoding, as the gsub's did.
    def html_escape(s)
      s = s.to_s
      # Text that is not valid in its encoding is scanned as binary:
      # CRuby escapes it byte by byte, where a regexp on the text
      # itself raises ArgumentError and a slice starting on a stray
      # continuation byte is refused.
      scan = s.valid_encoding? ? s : s.dup.force_encoding(Encoding::BINARY)
      # Nothing to escape is the common case for text that is already
      # safe, and the regexp scan that answers it runs in C where the
      # byte loop below would walk every byte in Ruby.
      return s.dup unless scan.match?(/[&<>"']/)
      out = +""
      n = scan.bytesize
      start = 0
      i = 0
      while i < n
        b = scan.getbyte(i)
        if b == 38 || b == 34 || b == 60 || b == 62 || b == 39 # & " < > '
          out << scan.byteslice(start, i - start) if i > start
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
      out << scan.byteslice(start, n - start) if start < n
      out.force_encoding(s.encoding)
      out
    end

    # A byte the escape keeps (alphanumerics and `-_.~`) is copied in
    # the run it sits in; any other byte is written as its percent
    # escape, per byte, so a multi-byte character becomes several.
    # Text that is not valid in its encoding is scanned as binary, as
    # in html_escape: a run slice ending on a stray continuation byte
    # is refused where CRuby writes its percent escape.
    def url_encode(s)
      s = s.to_s
      scan = s.valid_encoding? ? s : s.dup.force_encoding(Encoding::BINARY)
      out = +""
      n = scan.bytesize
      start = 0
      i = 0
      while i < n
        b = scan.getbyte(i)
        unless (b >= 48 && b <= 57) || (b >= 65 && b <= 90) || (b >= 97 && b <= 122) ||
               b == 95 || b == 45 || b == 46 || b == 126
          out << scan.byteslice(start, i - start) if i > start
          out << "%" << HEX_DIGITS[b >> 4] << HEX_DIGITS[b & 0x0F]
          start = i + 1
        end
        i += 1
      end
      out << scan.byteslice(start, n - start) if start < n
      out.force_encoding(s.encoding)
      out
    end

    alias h html_escape
    alias u url_encode
    module_function :h, :html_escape, :u, :url_encode
  end
end

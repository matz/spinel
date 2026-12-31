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
  VERSION = "6.0.7"

  def self.version = VERSION

  def initialize(input, trim_mode: nil, eoutvar: "_erbout")
    # A copy: CRuby compiles the template here, so a later change to the
    # caller's String does not reach it.
    @input = input.dup
    # Only "-" is supported; "<>", ">" and "%" change the output in
    # ways this renderer does not reproduce.
    unless trim_mode.nil? || trim_mode == "-"
      raise NotImplementedError, "ERB trim_mode #{trim_mode.inspect}: only \"-\" is supported"
    end
    @trim = trim_mode == "-"
    # A copy, as the template: src compiles at its first call, and CRuby
    # has read the name by then.
    @eoutvar = eoutvar.to_s.dup
    @src = nil
    @encoding = input.encoding
    @filename = nil
    @lineno = 0
  end

  attr_reader :encoding
  attr_accessor :filename, :lineno

  # erb.location = [filename, lineno]
  def location=((filename, lineno))
    @filename = filename
    @lineno = lineno if lineno
  end

  # The Ruby source of the template. `require "erb/compiler"` has the
  # compiler of CRuby's ERB and the src that runs it; a program that does
  # not show the source does not carry the compiler.
  def src
    raise NotImplementedError, "ERB#src needs the compiler: require \"erb/compiler\""
  end

  def result(_binding = nil)
    # a String of the caller's own, never the template
    return @input.dup unless @input.include?("<%")
    # comments, empty tags and `<%%` need no eval; a tag with code does
    render(nil)
  end

  def run(b = nil)
    print result(b)
    nil
  end

  # The words `<%= word %>` reads as Ruby's own and not as a local.
  RESERVED = %w[
    BEGIN END __ENCODING__ __FILE__ __LINE__ alias and begin break case class
    def defined? do else elsif end ensure false for if in module next nil not
    or redo rescue retry return self super then true undef unless until when
    while yield
  ]
  LOCAL_NAME = /\A[a-z_[^\x00-\x7F]][a-zA-Z0-9_[^\x00-\x7F]]*\z/

  # The Hash's values by the name of the local each is bound to. A key that
  # cannot name one is refused, as the binding CRuby sets them in refuses it.
  private def template_locals(vars)
    locals = {}
    vars.keys.each do |key|
      unless key.is_a?(Symbol) || key.is_a?(String)
        raise TypeError, "#{key.inspect} is not a symbol nor a string"
      end
      name = key.to_s
      raise NameError, "wrong local variable name '#{name}' for ERB" unless name.match?(LOCAL_NAME)
      locals[name] = vars[key]
    end
    locals
  end

  def result_with_hash(vars)
    render(vars)
  end

  # Where the tag whose content starts at `from` ends: the first `%>` that is
  # no `%%>`, which stands for a literal `%>` in a tag.
  private def tag_close(scan, from)
    close = scan.byteindex("%>", from)
    while close && close > from && scan.getbyte(close - 1) == 37 # "%"
      close = scan.byteindex("%>", close + 1)
    end
    close
  end

  private def render(vars)
    locals = vars.nil? ? {} : template_locals(vars)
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
      close = tag_close(scan, inner_start)
      if close.nil?
        # a tag that is not closed is text, without its `<%`, `<%=` or `<%#`
        first = scan.getbyte(inner_start)
        inner_start += 1 if !strip_left && (first == 61 || first == 35) # "=", "#"
        rest = scan.byteslice(inner_start, n - inner_start).gsub("%%>", "%>")
        rest.force_encoding(s.encoding) if restore_enc
        out << rest
        break
      end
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
      elsif vars.nil? && !body.start_with?("#")
        raise NotImplementedError, "ERB#result needs eval; render with result_with_hash"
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
        # a word of the language is no local, whatever the Hash holds
        if RESERVED.include?(name)
          case name
          when "nil" then next
          when "true", "false" then out << name
          when "self" then out << "main"
          when "__FILE__", "__LINE__", "__ENCODING__"
            raise NotImplementedError, "ERB tag <%#{body}%> needs eval; a compiled program renders <%= name %> from result_with_hash only"
          else raise SyntaxError, "ERB tag <%#{body}%>: unexpected '#{name}'"
          end
          next
        end
        unless name.match?(LOCAL_NAME)
          raise NotImplementedError, "ERB tag <%#{body}%> needs eval; a compiled program renders <%= name %> from result_with_hash only"
        end
        unless locals.key?(name)
          raise NameError, "undefined local variable or method '#{name}' for main"
        end
        out << locals[name].to_s
      else
        raise NotImplementedError, "ERB tag <%#{body}%> needs eval; a compiled program renders <%= name %> from result_with_hash only"
      end
    end
    out
  end

  module Native
    native_func :html_escape, [:string], :string, "sp_str_html_escape"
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

    # The five bytes CRuby escapes are ASCII, so lib/sp_str.c scans bytes
    # directly, keeping the argument's encoding (including invalid UTF-8).
    def html_escape(s)
      ERB::Native.html_escape(s.to_s)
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

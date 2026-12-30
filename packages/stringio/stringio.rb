# Spinel bundled `stringio` -- a carried-C spin package (Path B typed object).
#
# StringIO is a native-bound class: the struct and every method live in this
# package's C (sp_stringio.c, linked only when `require "stringio"` appears),
# and the declarations below are the compiler's entire knowledge of it. The
# compiler registers StringIO as a native class (a first-class object type:
# poly-capable, GC-managed, cls_id-dispatched) and emits direct typed calls to
# the declared symbols. Constructors receive the assigned cls_id first.
#
#   native_struct "Name", "c_struct"[, "finalizer"]
#   native_subclass "header", "scan"           (the class may be subclassed)
#   native_new    [arg_specs], "csym"          (arity-keyed; several allowed)
#   native_method :name, [arg_specs], ret, "csym"
#   specs: any | string | string? (nil-able) | int | float | bool | nil
#   a trailing rest takes every further argument, boxed: the C symbol gets a
#   count and an sp_RbVal array after the fixed arguments
#   native_subclass lets the program subclass the class: an instance of the
#   subclass embeds the struct, which the header defines, ahead of its own
#   instance variables; its scan calls the package's first, and each
#   constructor has an in-place twin (its name with `_new` read `_init`,
#   taking the object first) that the subclass's `super` in initialize calls
module StringIOPackage
  native_lib "stringio"
  native_obj "packages/stringio/sp_stringio.o"

  native_struct "StringIO", "sp_StringIO"
  native_subclass "packages/stringio/sp_stringio.h", "sp_StringIO_scan_gc"
  native_new [],                 "sp_StringIO_new"
  native_new [:string],          "sp_StringIO_new_s"
  native_new [:string, :string], "sp_StringIO_new_sm"
  native_new [:string, :int],    "sp_StringIO_new_si"   # IO::* flags
  native_new [:string, :any],    "sp_StringIO_new_sa"   # either, or nil, at run time
  native_new [:string, :any, :any], "sp_StringIO_new_saa" # a mode and the keyword options

  native_method :string,   [], :string,  "sp_StringIO_string"
  native_method :string=,  [:string], :string, "sp_StringIO_set_string"
  native_method :pos,      [], :int,     "sp_StringIO_pos"
  native_method :pos=,     [:int], :int, "sp_StringIO_set_pos"
  native_method :tell,     [], :int,     "sp_StringIO_tell"
  native_method :size,     [], :int,     "sp_StringIO_size"
  native_method :length,   [], :int,     "sp_StringIO_size"
  native_method :lineno,   [], :int,     "sp_StringIO_lineno"
  # :text -- a write payload: a String passes through, anything else is
  # written as its #to_s, as IO#write does
  native_method :write,    [:text], :int,   "sp_StringIO_write"
  native_method :write,    [:rest], :int, "sp_StringIO_write_va"
  native_method :<<,       [:text], :self,  "sp_StringIO_shl"
  native_method :puts,     [], :nil,     "sp_StringIO_puts_empty"
  native_method :puts,     [:string], :nil, "sp_StringIO_puts"
  native_method :puts,     [:any], :nil,  "sp_StringIO_puts_v1"
  native_method :puts,     [:any, :any], :nil, "sp_StringIO_puts_v2"
  native_method :puts,     [:any, :any, :any], :nil, "sp_StringIO_puts_v3"
  native_method :puts,     [:rest], :nil, "sp_StringIO_puts_va"
  native_method :print,    [:string], :nil, "sp_StringIO_print"
  native_method :print,    [:any], :nil,  "sp_StringIO_print_v1"
  native_method :print,    [:any, :any], :nil, "sp_StringIO_print_v2"
  native_method :print,    [:any, :any, :any], :nil, "sp_StringIO_print_v3"
  native_method :print,    [:rest], :nil, "sp_StringIO_print_va"
  native_method :putc,     [:int], :int, "sp_StringIO_putc_i"
  native_method :putc,     [:string], :string, "sp_StringIO_putc_s"
  native_method :putc,     [:any], :any, "sp_StringIO_putc_v"
  native_method :flush,    [], :self,    "sp_StringIO_flush"
  # the copy shares the String, position, line number and encoding
  native_method :dup,      [], :self,    "sp_StringIO_dup"
  native_method :clone,    [], :self,    "sp_StringIO_dup"
  native_method :read,     [], :string,  "sp_StringIO_read"
  native_method :read,     [:any], :string, "sp_StringIO_read_opt"
  native_method :read,     [:rest], :string, "sp_StringIO_read_va"
  native_method :gets,     [], :string?, "sp_StringIO_gets"
  native_method :gets,     [:string], :string?, "sp_StringIO_gets_sep"
  # the separator, the limit and `chomp:` (a keyword Hash boxes as the last
  # argument), decoded at run time: a lone Integer is the limit
  native_method :gets,     [:any], :string?, "sp_StringIO_gets_a1"
  native_method :gets,     [:any, :any], :string?, "sp_StringIO_gets_a2"
  native_method :gets,     [:any, :any, :any], :string?, "sp_StringIO_gets_a3"
  native_method :readline, [], :string,  "sp_StringIO_readline"
  native_method :readline, [:any], :string, "sp_StringIO_readline_a1"
  native_method :readline, [:any, :any], :string, "sp_StringIO_readline_a2"
  native_method :readline, [:any, :any, :any], :string, "sp_StringIO_readline_a3"
  native_method :readlines, [], :any,    "sp_StringIO_readlines"
  native_method :readlines, [:any], :any, "sp_StringIO_readlines_a1"
  native_method :readlines, [:any, :any], :any, "sp_StringIO_readlines_a2"
  native_method :readlines, [:any, :any, :any], :any, "sp_StringIO_readlines_a3"
  native_method :getc,     [], :string?, "sp_StringIO_getc"
  native_method :getbyte,  [], :any,     "sp_StringIO_getbyte"
  native_method :readbyte, [], :int,     "sp_StringIO_readbyte"
  native_method :readchar, [], :string,  "sp_StringIO_readchar"
  native_method :rewind,   [], :int,     "sp_StringIO_rewind"
  native_method :seek,     [:int], :int, "sp_StringIO_seek"
  native_method :seek,     [:int, :int], :int, "sp_StringIO_seek2"
  native_method :truncate, [:int], :int, "sp_StringIO_truncate"
  native_method :eof?,     [], :bool,    "sp_StringIO_eof_p"
  native_method :eof,      [], :bool,    "sp_StringIO_eof_p"
  native_method :close,    [], :void,    "sp_StringIO_close"
  native_method :closed?,  [], :bool,    "sp_StringIO_closed_p"
  native_method :close_read,    [], :nil,  "sp_StringIO_close_read"
  native_method :close_write,   [], :nil,  "sp_StringIO_close_write"
  native_method :closed_read?,  [], :bool, "sp_StringIO_closed_read_p"
  native_method :closed_write?, [], :bool, "sp_StringIO_closed_write_p"
  native_method :lineno=,  [:int], :int, "sp_StringIO_set_lineno"
  # the bytes #ungetc / #ungetbyte push back (below, in Ruby)
  native_method :__ungetbytes, [:string], :nil, "sp_StringIO_ungetbytes"
  # the StringIO's own encoding: 0 its String's, 1 BINARY, 2 UTF-8, 3..6
  # UTF-16LE, UTF-16BE, UTF-32LE, UTF-32BE (a byte order mark's: read as
  # BINARY, and a write raises)
  native_method :__set_enc, [:int], :self, "sp_StringIO_set_enc"
  native_method :__enc,     [], :int,      "sp_StringIO_enc"
  # BINARY from now on, its String too when the StringIO can write it. A
  # native :self like #flush: a Ruby `def binmode` answering a StringIO
  # mistyped `x.binmode` where x may also be an IO (the IO arm's sp_File *)
  native_method :binmode,   [], :self,     "sp_StringIO_binmode"
  # #reopen's in-place restart (below, in Ruby): the String, the sides its
  # mode leaves closed (1 read, 2 write), truncate, append
  native_method :__reopen,  [:string, :int, :int, :int], :nil, "sp_StringIO_restart"
  native_method :__check_mode, [:string], :nil, "sp_StringIO_check_mode"
  native_method :__attach,  [:any], :nil, "sp_StringIO_attach"
  # send(:initialize, ...), after StringIO.allocate
  native_method :initialize, [:rest], :nil, "sp_StringIO_initialize_va"
  native_method :sync,     [], :bool,    "sp_StringIO_sync"
  native_method :isatty,   [], :bool,    "sp_StringIO_isatty"
  native_method :tty?,     [], :bool,    "sp_StringIO_isatty"
  native_method :fsync,    [], :int,     "sp_StringIO_zero"

  # A StringIO reads and writes the String it is opened on, and #string
  # answers that String itself:
  #   native_share "name", [arg_specs], "kind"[, "csym"]
  #   kind "keeps" (a constructor's object keeps its first String argument,
  #   or a String of its own; a method's, its argument from then on) or
  #   "answers" (answers the String kept); csym is the form taking or
  #   answering that String as its shared handle (sp_String *).
  #   Strings, not Symbols: a binding's Symbols join the program's own.
  native_share "new",      [],                 "keeps",   "sp_StringIO_new_hn"
  native_share "new",      [:string],          "keeps",   "sp_StringIO_new_h"
  native_share "new",      [:string, :string], "keeps",   "sp_StringIO_new_hm"
  native_share "string",   [],                 "answers", "sp_StringIO_string_h"
  native_share "string=",  [:string],          "keeps",   "sp_StringIO_set_string_h"
  # kind "nil": a constructor's nil String makes a StringIO that holds
  # none, as CRuby's StringIO.new(nil), and a method answers nil while it
  # holds none. A program that can make one (a nil String handed to a
  # constructor, or an object a `StringIO.open` block lets out, which holds
  # none once the block ends: __open_none, by `__attach(nil)`) reads those answers as values
  # that may be nil; another reads them as it did.
  native_share "new",      "nil"
  native_share "string",   "nil"
  native_share "read",     "nil"
end

# StringIO.open: sugar over .new -- plain Ruby, no compiler knowledge needed.
# With a block, yields the io and returns the block's value; without, acts
# as .new.
class StringIO
  # A call written `self.name` runs a subclass's own method, where CRuby's C
  # calls the method; the others are the C's own work.

  # CRuby 4.0's stringio gem version
  VERSION = +"3.2.0" # not frozen, as in CRuby

  # Enumerable over its lines, which #each yields, as CRuby's StringIO is
  include Enumerable

  # io/console adds IO::generic_readable#getch to StringIO, which is #getc
  # (no keyword options: CRuby raises ArgumentError for them too). Here it
  # needs no require "io/console" to be present, where CRuby's needs one.
  def getch
    self.getc
  end

  # an empty one, open both ways, where CRuby's raises IOError
  # ("uninitialized stream") until #initialize
  def self.allocate
    new
  end

  def self.open(init = nil, mode = nil)
    io = if mode
      StringIO.new(init, mode)
    elsif init
      StringIO.new(init)
    else
      StringIO.new
    end
    return io unless block_given?
    # the block's value, and the io closed after it, as CRuby's (whose
    # #string then answers nil: a block that lets the io out runs in
    # __open_none, which drops the String; here nothing reads it after)
    begin
      yield io
    ensure
      io.close unless io.closed?
    end
  end

  # StringIO.open where the block lets the object out (the compiler calls
  # this one there): once the block ends it holds no String, as CRuby's
  def self.__open_none(init = nil, mode = nil)
    io = if mode
      StringIO.new(init, mode)
    elsif init
      StringIO.new(init)
    else
      StringIO.new
    end
    return io unless block_given?
    begin
      yield io
    ensure
      io.close unless io.closed?
      io.__attach(nil)   # (attached to no core's String: it holds none from now on)
    end
  end

  # No descriptor and no process: nil, as CRuby's StringIO answers
  # (a frozen one raises, as from any call that reads its state: #sync does)
  def fileno
    sync
    nil
  end

  def pid
    sync
    nil
  end

  def fcntl(*)
    raise NotImplementedError, "fcntl() function is unimplemented on this machine"
  end

  # readpartial / sysread / read_nonblock: read(n), but EOFError at the end
  # of the string, as CRuby's StringIO does. read_nonblock answers nil there
  # instead when given exception: false. A given buffer is emptied at the end.
  # Without a length (or a nil one) each reads the rest, "" at the end, as
  # read does. Neither passes its buffer on to the other: that changed how
  # the buffer parameter is passed, and the caller's buffer stopped seeing
  # the replace. With a length, a given buffer keeps its own encoding, as
  # CRuby's does, where replace alone gives it the read bytes' BINARY.
  def readpartial(maxlen = nil, outbuf = nil)
    if maxlen.nil?
      s = self.read
      return s unless outbuf
      outbuf.replace(s)
      return outbuf
    end
    sync   # (a frozen StringIO raises ahead of a bad length)
    n = __read_len(maxlen)
    raise IOError, "not opened for reading" if closed_read?
    s = n == 0 ? String.new : self.read(n)   # a new BINARY String, as CRuby's
    if s.nil?
      if outbuf
        enc = outbuf.encoding
        outbuf.replace("")
        outbuf.force_encoding(enc)
      end
      raise EOFError, "end of file reached"
    end
    return s unless outbuf
    enc = outbuf.encoding
    outbuf.replace(s)
    outbuf.force_encoding(enc)
  end
  alias sysread readpartial

  def read_nonblock(maxlen, outbuf = nil, exception: true)
    if maxlen.nil?
      s = read
      return s unless outbuf
      outbuf.replace(s)
      return outbuf
    end
    sync   # (a frozen StringIO raises ahead of a bad length)
    n = __read_len(maxlen)
    raise IOError, "not opened for reading" if closed_read?
    s = n == 0 ? String.new : read(n)   # a new BINARY String, as CRuby's
    if s.nil?
      if outbuf
        enc = outbuf.encoding
        outbuf.replace("")
        outbuf.force_encoding(enc)
      end
      raise EOFError, "end of file reached" if exception
      return nil
    end
    return s unless outbuf
    enc = outbuf.encoding
    outbuf.replace(s)
    outbuf.force_encoding(enc)
  end

  # a read length: an Integer, or what #to_int makes one; not negative
  def __read_len(maxlen)
    n = if maxlen.is_a?(Integer)
      maxlen
    elsif maxlen.respond_to?(:to_int)
      maxlen.to_int
    else
      raise TypeError, "no implicit conversion of #{maxlen.class} into Integer"
    end
    raise ArgumentError, "negative length #{n} given" if n < 0
    n
  end

  # The bytes at an offset, leaving the position alone; a given buffer takes
  # them and is the answer.
  def pread(len, offset, outbuf = nil)
    n = __int_arg(len)
    off = __int_arg(offset)
    raise ArgumentError, "negative string size (or size too big): #{n}" if n < 0
    raise IOError, "not opened for reading" if closed_read?
    return String.new if n == 0
    raise Errno::EINVAL, "pread: Invalid offset argument: #{off}" if off < 0
    str = string
    raise EOFError, "end of file reached" if off >= str.bytesize
    s = str.byteslice(off, n).b
    return s if outbuf.nil?
    outbuf.replace(s)
    outbuf.force_encoding(Encoding::BINARY)
  end

  # an Integer argument, through #to_int, else TypeError
  def __int_arg(v)
    return v if v.is_a?(Integer)
    raise TypeError, "no implicit conversion from nil to integer" if v.nil?
    unless v.respond_to?(:to_int)
      raise TypeError, "no implicit conversion of #{__type_name(v)} into Integer"
    end
    v.to_int
  end

  # a value's name in a conversion's TypeError: its class, or itself
  def __type_name(v)
    v.nil? || v == true || v == false ? v.inspect : v.class.to_s
  end

  # syswrite: write, of one argument (the bytes written)
  def syswrite(s)
    self.write(s)
  end

  # The iteration surface, plain Ruby over gets / getc / getbyte. Without a
  # block each answers an Enumerator, as CRuby's does.
  def each_line(sep = $/, limit = nil, chomp: false)
    raise IOError, "not opened for reading" if closed_read?
    return to_enum(:each_line, sep, limit, chomp: chomp) unless block_given?
    # new locals: the spliced parameters would follow a block that rebinds the
    # variables passed in
    s = sep.is_a?(String) ? sep.to_s : sep
    l = limit
    # a lone Integer (or Float) is the limit, as it is for gets
    if l.nil? && (s.is_a?(Integer) || s.is_a?(Float))
      l = s.to_i
      s = "\n"
    end
    l = l.to_i if l.is_a?(Float)
    raise ArgumentError, "invalid limit: 0 for each_line" if l == 0
    if l.nil? && !chomp
      while (line = gets(s))
        yield line
      end
    else
      while (line = gets(s, l, chomp: chomp))
        yield line
      end
    end
    self
  end

  def each(sep = "\n", limit = nil, chomp: false, &blk)
    each_line(sep, limit, chomp: chomp, &blk)
  end


  def each_char
    return to_enum(:each_char) unless block_given?
    while (ch = getc)
      yield ch
    end
    self
  end

  def each_byte
    return to_enum(:each_byte) unless block_given?
    while !eof?
      yield getbyte
    end
    self
  end

  def each_codepoint
    return to_enum(:each_codepoint) unless block_given?
    while (ch = getc)
      # a position inside a multibyte character: getc answers the stray bytes
      raise ArgumentError, "invalid byte sequence in #{ch.encoding}" unless ch.valid_encoding?
      yield ch.ord
    end
    self
  end

  # #ungetc / #ungetbyte: push a String's bytes (an Integer: the character
  # of that codepoint, or that byte) back in front of the position, as
  # CRuby's StringIO does; nil pushes nothing. Both answer nil.
  def ungetc(c)
    raise IOError, "not opened for reading" if closed_read?
    return nil if c.nil?
    if c.is_a?(Integer)
      __ungetbytes(external_encoding == Encoding::BINARY ? c.chr : c.chr(Encoding::UTF_8))
    else
      __ungetbytes(__str_arg(c))
    end
    nil
  end

  def ungetbyte(c)
    raise IOError, "not opened for reading" if closed_read?
    return nil if c.nil?
    if c.is_a?(Integer)
      __ungetbytes((c & 0xff).chr)
    else
      __ungetbytes(__str_arg(c))
    end
    nil
  end

  # a String argument, through #to_str, else TypeError (CRuby's StringValue)
  def __str_arg(c)
    return c if c.is_a?(String)
    raise TypeError, "no implicit conversion of #{c.class} into String" unless c.respond_to?(:to_str)
    c.to_str
  end

  # printf: the formatted String, written; nil, as IO#printf answers
  def printf(*args)
    raise ArgumentError, "too few arguments" if args.empty?
    self.write(format(*args))
    nil
  end

  # write_nonblock never blocks on a String: it is #write
  def write_nonblock(s, exception: true)
    self.write(s)
  end

  # A StringIO is always in sync
  def sync=(v)
    sync
    v
  end

  # The StringIO's own encoding once #binmode or #set_encoding set one, else
  # its String's
  def external_encoding
    e = __enc
    if e == 1
      Encoding::BINARY
    elsif e == 2
      Encoding::UTF_8
    elsif e == 3
      Encoding::UTF_16LE
    elsif e == 4
      Encoding::UTF_16BE
    elsif e == 5
      Encoding::UTF_32LE
    elsif e == 6
      Encoding::UTF_32BE
    else
      string.encoding
    end
  end

  def internal_encoding
    nil
  end

  # An Encoding or its name ("ext:int" takes the first); nil is the default
  # external, UTF-8. Spinel's Strings are UTF-8 or BINARY, so another
  # encoding raises rather than read as one of them.
  def set_encoding(ext, int = nil, **opts)
    name = ext.nil? ? "UTF-8" : ext.to_s.split(":").first.to_s.upcase
    if name == "UTF-8"
      __set_enc(2)
    elsif name == "ASCII-8BIT" || name == "BINARY"
      __set_enc(1)
    else
      raise NotImplementedError, "StringIO#set_encoding(#{name}): spinel's Strings are UTF-8 or ASCII-8BIT"
    end
    self
  end

  # A byte order mark at the start is skipped, and the StringIO's encoding
  # becomes its encoding (its String's too when it can write it), as CRuby's;
  # nil when there is none or the StringIO is not readable. Spinel has no
  # UTF-16/32 Strings: under their marks the StringIO reads BINARY, and a
  # write raises NotImplementedError.
  def set_encoding_by_bom
    return nil if closed_read?
    s = string
    n = s.bytesize
    b0 = n > 0 ? s.getbyte(0) : -1
    b1 = n > 1 ? s.getbyte(1) : -1
    if n >= 3 && b0 == 0xEF && b1 == 0xBB && s.getbyte(2) == 0xBF
      __bom(3, 2)
      Encoding::UTF_8
    elsif n >= 4 && b0 == 0xFF && b1 == 0xFE && s.getbyte(2) == 0 && s.getbyte(3) == 0
      __bom(4, 5)
      Encoding::UTF_32LE
    elsif n >= 2 && b0 == 0xFF && b1 == 0xFE
      __bom(2, 3)
      Encoding::UTF_16LE
    elsif n >= 2 && b0 == 0xFE && b1 == 0xFF
      __bom(2, 4)
      Encoding::UTF_16BE
    elsif n >= 4 && b0 == 0 && b1 == 0 && s.getbyte(2) == 0xFE && s.getbyte(3) == 0xFF
      __bom(4, 6)
      Encoding::UTF_32BE
    end
  end

  def __bom(len, enc)
    self.pos = len
    __set_enc(enc)
  end

  # #reopen: start over -- with no argument on an empty String, read-write;
  # on a String (and a mode: a String, or IO::* flags); or as a copy of
  # another StringIO (#to_strio converts), CRuby's argument forms. Position
  # and line number restart at 0 (a copy takes the other's).
  def reopen(*args)
    if args.empty?
      __reopen(+"", 0, 0, 0)
    elsif args.size == 1 && !args[0].is_a?(String)
      o = args[0]
      o = o.to_strio if !o.is_a?(StringIO) && o.respond_to?(:to_strio)
      raise TypeError, "can't convert #{__type_name(args[0])} into StringIO" unless o.is_a?(StringIO)
      __attach(o)
    else
      str = __str_arg(args[0])
      if args.size == 1
        __reopen(str, str.frozen? ? 2 : 0, 0, 0)
      elsif args[1].is_a?(Integer)
        m = args[1]
        acc = m & 3
        sides = acc == File::WRONLY ? 1 : (acc == File::RDWR ? 0 : 2)
        __reopen(str, sides, (m & File::TRUNC) != 0 ? 1 : 0, (m & File::APPEND) != 0 ? 1 : 0)
      else
        ms = __str_arg(args[1])
        __check_mode(ms)
        c = ms[0]
        sides = ms.include?("+") ? 0 : (c == "r" ? 2 : 1)
        __reopen(str, sides, c == "w" ? 1 : 0, c == "a" ? 1 : 0)
      end
    end
    self
  end
end

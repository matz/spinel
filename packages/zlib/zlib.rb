# Spinel bundled `zlib` -- DEFLATE (RFC 1951), zlib (RFC 1950) and gzip
# (RFC 1952) over the package's own C (sp_zlib.c).
#
# What is here: Zlib.inflate / .deflate and the Inflate / Deflate objects,
# GzipReader / GzipWriter over a whole file, crc32 and adler32.
#
# What is absent is absent the way a subset is:
#
# * Inflate reads a stream in pieces: each piece answers what it completes.
#   It keeps the input of the block it is in, so a stream written as one
#   block is held whole while it is read. Zlib.inflate, Zlib.gunzip and
#   GzipReader take a whole stream.
# * deflate is zlib's algorithm (sp_zlib.c), and a Deflate keeps its encoder
#   in C between calls as libz keeps its z_stream: the window, the hash
#   chains and the symbols of the block not yet written. A stream is byte
#   for byte what CRuby writes through libz at that level however it is
#   written -- in one call (Zlib.deflate, Zlib.gzip), or in pieces with
#   NO_FLUSH, SYNC_FLUSH, FULL_FLUSH, #<<, #params, #set_dictionary (which
#   is matched into) and GzipWriter with or without sync. Where CRuby's own
#   output buffer decides the bytes (a flush whose empty block fills it is
#   written twice, as libz does; level 0 sizes its stored blocks by it) the
#   buffer is modelled. GzipWriter's headers are CRuby's, with the time of
#   the first write as mtime unless one is set.
# * mem_level and strategy are accepted and ignored: memLevel 8 and the
#   default strategy, which is what CRuby uses unless told otherwise.
# * Inflate's #data_type is 0 before the stream ends and 64 once it has;
#   libz answers its bit buffer's state in between, and Spinel answers 0.
# * GzipReader reads a whole member; a multi-member .gz stops after the first,
#   as CRuby's does without #each_entry.
module Zlib
  # the versions of CRuby's extension and of the zlib whose output this makes
  VERSION = "3.2.3"
  ZLIB_VERSION = "1.3.1"

  MAX_WBITS = 15

  NO_COMPRESSION      = 0
  BEST_SPEED          = 1
  BEST_COMPRESSION    = 9
  DEFAULT_COMPRESSION = -1

  NO_FLUSH      = 0
  SYNC_FLUSH    = 2
  FULL_FLUSH    = 3
  FINISH        = 4

  # mem_level and strategy: accepted and ignored (see the note above)
  DEF_MEM_LEVEL = 8
  MAX_MEM_LEVEL = 9
  FILTERED      = 1
  HUFFMAN_ONLY  = 2
  RLE           = 3
  FIXED         = 4
  DEFAULT_STRATEGY = 0

  # ZStream#data_type: what zlib guesses the input is, from the first block
  # Deflate writes (UNKNOWN until then).
  BINARY  = 0
  ASCII   = 1
  TEXT    = 1
  UNKNOWN = 2

  class Error < StandardError; end
  class StreamEnd < Error; end
  class NeedDict < Error; end
  class DataError < Error; end
  class StreamError < Error; end
  class MemError < Error; end
  class BufError < Error; end
  class VersionError < Error; end

  # What GzipReader and GzipWriter are. Like ZStream it is not made itself.
  class GzipFile
    # CRuby's error for a gzip stream used out of order (a header field set
    # after the header went out, a closed stream)
    class Error < Zlib::Error; end
    class NoFooter < Error; end
    class CRCError < Error; end
    class LengthError < Error; end

    def initialize(*)
      raise TypeError, "allocator undefined for #{self.class}"
    end
  end

  # What Inflate and Deflate are.
  class ZStream
    def initialize(*)
      raise TypeError, "allocator undefined for #{self.class}"
    end
  end

  # the OS a gzip header names (CRuby's Zlib::OS_CODE on Unix)
  OS_MSDOS = 0
  OS_AMIGA = 1
  OS_VMS = 2
  OS_UNIX = 3
  OS_VMCMS = 4
  OS_ATARI = 5
  OS_OS2 = 6
  OS_MACOS = 7
  OS_ZSYSTEM = 8
  OS_CPM = 9
  OS_TOPS20 = 10
  OS_WIN32 = 11
  OS_QDOS = 12
  OS_RISCOS = 13
  OS_UNKNOWN = 0xff
  OS_CODE = OS_UNIX

  module Native
    native_lib "zlib"
    native_obj "packages/zlib/sp_zlib.o"
    # :string return: the C side builds a length-set BINARY string on the GC
    # heap, so an embedded NUL survives and no strlen is taken of it.
    native_func :inflate,    [:string, :int],       :string, "sp_zlib_inflate"
    native_func :inflate_part, [:string, :int, :int, :string], :string, "sp_zlib_inflate_part"
    native_func :inflate_at, [:int],                :int,    "sp_zlib_inflate_at"
    native_func :inflate_used, [],                  :int,    "sp_zlib_inflate_used"
    native_func :deflate,    [:string, :int, :int], :string, "sp_zlib_deflate"
    # A Deflate's encoder (Zlib::DeflateState), and the calls on it
    native_func :deflater_run, [:any, :string, :int, :string, :int], :string, "sp_zlib_deflater_run"
    native_func :deflater_detach, [:any],         :int,    "sp_zlib_deflater_detach"
    native_func :deflater_appended, [:any, :int], :int,    "sp_zlib_deflater_appended"
    native_func :deflater_params, [:any, :int],   :string, "sp_zlib_deflater_params"
    native_func :deflater_dictionary, [:any, :string, :int], :int, "sp_zlib_deflater_dictionary"
    native_func :deflater_reset, [:any],          :int,    "sp_zlib_deflater_reset"
    native_func :deflater_end,   [:any],          :int,    "sp_zlib_deflater_end"
    native_func :deflater_copy,  [:any, :any],    :int,    "sp_zlib_deflater_copy"
    native_func :deflater_info,  [:any, :int],    :any,    "sp_zlib_deflater_info"
    native_func :deflater_set_avail, [:any, :int], :int,   "sp_zlib_deflater_set_avail"
    native_func :deflater_take_in, [:any],        :string, "sp_zlib_deflater_take_in"
    native_func :last_code,  [],                    :int,    "sp_zlib_last_code"
    native_func :crc32,      [:string, :any],       :any,    "sp_zlib_crc32_of"
    native_func :adler32,    [:string, :any],       :any,    "sp_zlib_adler32_of"
    native_func :last_error, [],                    :cstring, "sp_zlib_last_error"

    native_struct "Zlib::DeflateState", "sp_zlib_deflater", "sp_zlib_deflater_fin"
    native_new [:int, :int], "sp_zlib_deflater_new"
  end

  module_function

  # The start value is an unsigned long, as CRuby converts it: a negative one
  # wraps, one past 64 bits is a RangeError.
  def crc32(str = "", crc = 0)
    crc = __int(crc, 0)
    raise RangeError, "bignum too big to convert into 'unsigned long'" if crc.bit_length > 64
    return 0 if str.nil?
    Native.crc32(str, crc)
  end

  def adler32(str = "", adler = 1)
    adler = __int(adler, 1)
    raise RangeError, "bignum too big to convert into 'unsigned long'" if adler.bit_length > 64
    return 1 if str.nil?
    Native.adler32(str, adler)
  end

  # The 256 entries of the CRC-32 table (polynomial 0xedb88320), as zlib's
  # get_crc_table answers them.
  def crc_table
    (0...256).map do |n|
      c = n
      8.times { c = c & 1 == 1 ? 0xedb88320 ^ (c >> 1) : c >> 1 }
      c
    end
  end

  def zlib_version
    ZLIB_VERSION
  end

  # The checksum of two runs of bytes one after the other, from the checksum
  # of each and the length of the second: zlib's crc32_combine, which
  # multiplies polynomials modulo the CRC's (bit 31 is x**0).
  def crc32_combine(crc1, crc2, len2)
    crc1 = __long(crc1, 64) & 0xffffffff
    crc2 = __long(crc2, 64) & 0xffffffff
    n = __long(len2, 63)
    return 0 if n < 0
    shift = 0x80000000    # x**0
    power = 0x00800000    # x**8, a byte
    while n > 0
      shift = __crc_multiply(power, shift) if n & 1 == 1
      power = __crc_multiply(power, power)
      n >>= 1
    end
    __crc_multiply(shift, crc1) ^ crc2
  end

  def __crc_multiply(a, b)
    product = 0
    bit = 0x80000000
    while bit > 0
      product ^= b if a & bit != 0
      b = b & 1 == 1 ? (b >> 1) ^ 0xedb88320 : b >> 1
      bit >>= 1
    end
    product
  end

  # As crc32_combine; the two halves of an Adler-32 are sums modulo 65521.
  def adler32_combine(adler1, adler2, len2)
    adler1 = __long(adler1, 64) & 0xffffffff
    adler2 = __long(adler2, 64) & 0xffffffff
    n = __long(len2, 63)
    return 0xffffffff if n < 0
    n %= 65521
    low = (adler1 & 0xffff) + (adler2 & 0xffff) + 65520
    high = n * (adler1 & 0xffff) % 65521 + (adler1 >> 16) + (adler2 >> 16) + 65521 - n
    # (zlib takes the modulus off so many times and no more, which shows only
    # in what no string sums to)
    low -= 65521 if low >= 65521
    low -= 65521 if low >= 65521
    high -= 131042 if high >= 131042
    high -= 65521 if high >= 65521
    (low | (high << 16)) & 0xffffffff
  end

  # A C long, unsigned when it has 64 bits
  def __long(value, bits)
    n = if value.is_a?(Integer)
          value
        elsif value.is_a?(Float)
          value.to_i
        elsif value.respond_to?(:to_int)
          value.to_int
        else
          name = value.nil? || value == true || value == false ? value.inspect : value.class.to_s
          raise TypeError, "no implicit conversion of #{name} into Integer"
        end
    if n.bit_length > bits
      raise RangeError, "bignum too big to convert into '#{bits == 64 ? "unsigned long" : "long"}'"
    end
    n
  end

  # A malformed stream answers nil from the C side; the message it left behind
  # is the one zlib would have given, so the exception reads the same. The
  # errors of a gzip member (SP_Z_GZ_* in sp_zlib.c) are zlib's own here, as
  # libz gives them, and GzipFile's in inflate_member.
  def raw_inflate(str, window_bits)
    out = Native.inflate(str, window_bits)
    if out.nil?
      code = Native.last_code
      raise BufError, Native.last_error if code == -5
      raise MemError, Native.last_error if code == -4
      raise BufError, "buffer error" if code == -101 || code == -102 || code == -107
      raise DataError, "incorrect data check" if code == -103
      raise DataError, "incorrect length check" if code == -104
      raise DataError, "incorrect header check" if code == -105
      raise DataError, "unknown compression method" if code == -106
      raise DataError, Native.last_error
    end
    out
  end

  # The gzip member of Zlib.gunzip and GzipReader. A trailer that is cut is
  # none to the reader.
  def inflate_member(str, reader = false)
    out = Native.inflate(str, MAX_WBITS + 16)
    if out.nil?
      code = Native.last_code
      raise MemError, Native.last_error if code == -4
      raise GzipFile::NoFooter, "footer is not found" if code == -102 || (reader && code == -107)
      raise GzipFile::CRCError, Native.last_error if code == -103
      raise GzipFile::LengthError, Native.last_error if code == -104
      raise GzipFile::Error, Native.last_error if code <= -101
      raise DataError, Native.last_error
    end
    out
  end

  def raw_deflate(str, level, window_bits)
    out = Native.deflate(str, level, window_bits)
    raise Error, Native.last_error if out.nil?
    out
  end

  # A deflater call's failure as CRuby raises it: zlib's error code
  # (Native.last_code) picks the class.
  def __raise_code(msg)
    code = Native.last_code
    raise BufError, msg if code == -5
    raise StreamError, msg if code == -2
    raise MemError, msg if code == -4
    raise Error, msg
  end

  # An Integer argument as CRuby converts it: nil for its default, else
  # to_int, a Float truncated, and a String a TypeError.
  def __int(value, ifnil)
    return ifnil if value.nil?
    return value if value.is_a?(Integer)
    return value.to_i if value.is_a?(Float)
    unless value.respond_to?(:to_int, true)   # (a private one will do)
      raise TypeError, "no implicit conversion of #{value.class} into Integer"
    end
    i = value.__send__(:to_int)
    unless Integer === i   # (=== and bind_call: `i` can be a BasicObject)
      got = Kernel.instance_method(:class).bind_call(i)
      raise TypeError, "can't convert #{value.class} to Integer (#{value.class}#to_int gives #{got})"
    end
    i
  end

  # A flush mode, a level or a window size as CRuby takes it (FIXNUMARG): a C
  # int, so a larger one is a RangeError.
  def __flush_mode(mode, ifnil)
    m = __int(mode, ifnil)
    raise RangeError, "integer #{m} too big to convert to 'int'" if m > 2147483647
    raise RangeError, "integer #{m} too small to convert to 'int'" if m < -2147483648
    Integer(m)   # typed, so what a stream keeps of it is not boxed
  end

  # An option of a stream, in the range zlib takes.
  def __option(value, ifnil, min, max)
    n = __flush_mode(value, ifnil)
    raise StreamError, "stream error" if n < min || n > max
    n
  end

  def __level(level)
    __option(level, DEFAULT_COMPRESSION, DEFAULT_COMPRESSION, BEST_COMPRESSION)
  end

  # A strategy is checked, and then not used (see the note at the top).
  def __strategy(strategy)
    __option(strategy, DEFAULT_STRATEGY, 0, 4)
  end

  # The bytes a stream is handed: a String, or what #to_str answers.
  def __string(value)
    return value if value.is_a?(String)
    if value.nil? || true == value || false == value
      raise TypeError, "no implicit conversion of #{value.inspect} into String"
    end
    unless value.respond_to?(:to_str, true)
      raise TypeError, "no implicit conversion of #{value.class} into String"
    end
    str = value.__send__(:to_str)
    return str if String === str
    got = Kernel.instance_method(:class).bind_call(str)
    raise TypeError, "can't convert #{value.class} to String (#{value.class}#to_str gives #{got})"
  end

  # ZStream#avail_out='s size, a C int as CRuby takes it. A negative one
  # overruns CRuby's buffer; here it is refused, as a String's size is.
  def __avail_size(size)
    raise TypeError, "no implicit conversion from nil to integer" if size.nil?
    n = __flush_mode(size, 0)
    raise ArgumentError, "negative string size (or size too big)" if n < 0
    n
  end

  def __check_code(rc)
    return if rc == 0
    raise MemError, "insufficient memory" if rc == -4
    raise StreamError, "stream error"
  end

  def inflate(str)
    raw_inflate(__string(str), MAX_WBITS)
  end

  def deflate(str, level = DEFAULT_COMPRESSION)
    raw_deflate(__string(str), __level(level), MAX_WBITS)
  end

  def gunzip(str)
    inflate_member(__string(str))
  end

  # CRuby's Zlib.gzip writes the header GzipWriter writes (the time of the
  # call, XFL 2 at BEST_COMPRESSION and 4 at BEST_SPEED, OS Unix), not
  # libz's, around the same deflate body.
  def gzip(str, level: DEFAULT_COMPRESSION, strategy: nil)
    lv = __level(level)
    __strategy(strategy)
    str = __string(str)
    body = raw_deflate(str, lv, -MAX_WBITS)
    t = Time.now.to_i
    xfl = lv == BEST_COMPRESSION ? 2 : (lv == BEST_SPEED ? 4 : 0)
    out = [0x1f, 0x8b, 8, 0, t & 0xff, (t >> 8) & 0xff, (t >> 16) & 0xff, (t >> 24) & 0xff,
           xfl, OS_CODE].pack("C*")
    out << body
    out << [crc32(str), str.bytesize & 0xffffffff].pack("VV")
    out
  end

  # A stream is inflated as it comes: each piece answers the output it
  # completes. This side reads the zlib or gzip header, checks the trailer
  # and keeps what the C side needs to go on: the input of the block being
  # read, where in it the last piece stopped, and the last 32K of output,
  # which is as far back as a match reaches.
  class Inflate < ZStream
    WINDOW = 32768

    # With a block, the output goes to the block and the call answers nil,
    # as CRuby's does
    def self.inflate(str)
      out = Zlib.raw_inflate(Zlib.__string(str), Zlib::MAX_WBITS)
      return out unless block_given?
      yield out
      nil
    end

    def initialize(window_bits = Zlib::MAX_WBITS)
      wbits = Zlib.__option(window_bits, Zlib::MAX_WBITS, -15, 47)
      # the window's size is the low four bits, 0 for the stream's own
      bits = wbits < 0 ? -wbits : wbits & 15
      raise StreamError, "stream error" if bits > 0 && bits < 8
      @window_bits = wbits
      @stage = :header
      @gzip = false
      @buf = String.new
      @out = String.new
      @window = String.new
      @bit = 0
      @resume = 0
      @check = wbits < 0 ? 0 : 1
      @total_in = 0
      @total_out = 0
      @closed = false
      @dict_id = nil
      @ob_live = false
      @ob_len = 0
      @ob_cap = 0
      @ob_avail = 0
    end

    # Back to the start of a stream, the input and output not handed over
    # dropped, with the window_bits it was made with.
    def reset
      ready
      @stage = :header
      @gzip = false
      @buf = String.new
      @out = String.new
      @window = String.new
      @bit = 0
      @resume = 0
      @check = raw? ? 0 : 1
      @total_in = 0
      @total_out = 0
      @dict_id = nil
      @ob_live = false
      nil
    end

    def <<(str)
      ready
      s = str.nil? ? "" : Zlib.__string(str)
      if finished?
        pass(s)
      else
        read(s)
        pass_rest if finished?
      end
      self
    end

    # What the stream gave so far and was not handed over yet. Past the end
    # of the stream the input goes in the output buffer, as CRuby passes it
    # through, for the next call that answers; this one answers nothing.
    # With a block, the output goes to the block (when there is any) and
    # the call answers nil, as CRuby's does; so does #finish.
    def inflate(str = nil)
      return inflate_output(str) unless block_given?
      out = inflate_output(str)
      yield out unless out.empty?
      nil
    end

    # The rest of the output, then the input that came after the stream. A
    # stream that has not ended is a BufError, and can still be fed.
    def finish
      return finish_output unless block_given?
      out = finish_output
      yield out unless out.empty?
      nil
    end

    def inflate_output(str)
      ready
      return finish_output if str.nil?
      s = Zlib.__string(str)
      if finished?
        pass(s)
        return String.new
      end
      read(s)
      out = take
      pass_rest if finished?
      out
    end

    def finish_output
      ready
      raise BufError, "buffer error" unless finished?
      take
    end
    private :inflate_output, :finish_output

    def total_in
      ready
      @total_in
    end

    # The bytes inflated so far, handed over or not
    def total_out
      ready
      @total_out
    end

    def finished?
      ready
      @stage == :ended
    end

    def close
      ready
      @out = String.new   # CRuby's buffer goes with the stream
      @ob_live = false
      @closed = true
      nil
    end

    def closed?
      @closed
    end

    alias stream_end? finished?
    alias ended? closed?
    alias end close

    # After a NeedDict: the dictionary the stream was written with, checked
    # against the id its header names, becomes the window the blocks reach
    # back into, and the input held since goes on being read. Input past
    # the end of the stream goes through to the output buffer, as after a
    # read (CRuby keeps it on some paths and drops it on others; it is
    # never lost here).
    def set_dictionary(dict)
      ready
      d = Zlib.__string(dict).b
      raise StreamError, "stream error" if @dict_id.nil?
      raise DataError, "data error" unless Zlib.adler32(d) == @dict_id
      @dict_id = nil
      @window = d.bytesize > WINDOW ? d.byteslice(d.bytesize - WINDOW, WINDOW) : d
      @buf = @buf.byteslice(6, @buf.bytesize - 6)
      @stage = :blocks
      blocks
      trailer if @stage == :trailer
      pass_rest if @stage == :ended
      dict
    end

    # The checksum of the output so far: adler32 for zlib, crc32 for gzip
    def adler
      ready
      @check
    end

    # libz reads each call's input whole: what it has not decoded yet is
    # its own state, and input past the end waits for #finish in CRuby's
    # input buffer, not in libz's
    def avail_in
      0
    end

    # The room left in CRuby's output buffer: as it grows, where the output
    # this side gives matches libz's (it can lag inside a block, whose
    # input it keeps until the block ends)
    def avail_out
      @ob_live ? @ob_avail : 0
    end

    def avail_out=(size)
      ready
      n = Zlib.__avail_size(size)
      if !@ob_live
        @ob_live = true
        @ob_len = 0
        @ob_cap = n
        @ob_avail = n
      elsif @ob_avail != n
        @ob_cap = @ob_len + n if @ob_cap < @ob_len + n
        @ob_avail = n
      end
      size
    end

    # CRuby's input buffer: always empty here, as #avail_in says
    def flush_next_in
      String.new
    end

    # libz's strm->data_type: 0 before the stream, 64 (its last block
    # decoded) once it has ended. Between, libz answers its bit buffer's
    # state, which depends on how the input came in pieces; 0 stands for it.
    # After #reset it is 0, as zlib 1.4's inflateReset sets it; older libz
    # leaves the 64 of the stream before.
    def data_type
      ready
      @stage == :ended ? 64 : 0
    end

    # The output not handed over yet ("" once closed, as CRuby's)
    def flush_next_out
      take
    end

    private

    def ready
      raise Error, "stream is not ready" if @closed
    end

    def take
      out = @out
      @out = String.new
      @ob_live = false
      out
    end

    def read(str)
      @buf << str
      return if @stage == :ended
      ob_grow if (!@ob_live || @ob_avail == 0) && !str.empty?   # a run starts with room
      @total_in += str.bytesize
      header if @stage == :header
      blocks if @stage == :blocks
      trailer if @stage == :trailer
    end

    def raw?
      @window_bits < 0
    end

    # With +32 the first two bytes say which wrapper the stream is in.
    def header
      size = 0
      unless raw?
        return if @buf.bytesize < 2
        @gzip = @window_bits >= 16 &&
          (@window_bits < 32 || (@buf.getbyte(0) == 0x1f && @buf.getbyte(1) == 0x8b))
        size = @gzip ? gzip_header : zlib_header
        return if size < 0
        @check = 0 if @gzip
      end
      @buf = @buf.byteslice(size, @buf.bytesize - size)
      @stage = :blocks
    end

    # The size of the header, or -1 while more of it is to come.
    def zlib_header
      cmf = @buf.getbyte(0)
      flg = @buf.getbyte(1)
      raise DataError, "incorrect header check" unless ((cmf << 8) | flg) % 31 == 0
      raise DataError, "unknown compression method" unless cmf & 0x0f == 8
      limit = @window_bits % 16
      raise DataError, "invalid window size" if limit > 0 && (cmf >> 4) + 8 > limit
      return 2 if flg & 0x20 == 0
      return -1 if @buf.bytesize < 6
      @dict_id = @buf.byteslice(2, 4).unpack("N")[0]
      raise NeedDict, "need dictionary"
    end

    def gzip_header
      raise DataError, "incorrect header check" unless @buf.getbyte(0) == 0x1f && @buf.getbyte(1) == 0x8b
      raise DataError, "unknown compression method" if @buf.bytesize > 2 && @buf.getbyte(2) != 8
      raise DataError, "unknown header flags set" if @buf.bytesize > 3 && @buf.getbyte(3) & 0xe0 != 0
      return -1 if @buf.bytesize < 10
      flags = @buf.getbyte(3)
      size = 10
      if flags & 4 != 0
        return -1 if @buf.bytesize < size + 2
        size += 2 + @buf.getbyte(size) + (@buf.getbyte(size + 1) << 8)
      end
      size = after_nul(size) if flags & 8 != 0
      size = after_nul(size) if flags & 16 != 0 && size >= 0
      return -1 if size < 0
      size += 2 if flags & 2 != 0
      size > @buf.bytesize ? -1 : size
    end

    # Past the NUL that ends a name or a comment starting at `at`.
    def after_nul(at)
      at += 1 while at < @buf.bytesize && @buf.getbyte(at) != 0
      at < @buf.bytesize ? at + 1 : -1
    end

    # The input before the block the C side stopped in is done with; the
    # block itself stays until it ends, since its header is read again.
    def blocks
      out = Native.inflate_part(@buf, @bit, @resume, @window)
      raise DataError, Native.last_error if out.nil?
      at = Native.inflate_at(0)
      @resume = Native.inflate_at(1)
      ended = Native.inflate_at(2) == 1
      written(out) unless out.empty?
      drop = ended ? (at + 7) / 8 : at / 8
      @bit = ended ? 0 : at % 8
      @resume -= drop * 8 if @resume > 0
      @buf = @buf.byteslice(drop, @buf.bytesize - drop) if drop > 0
      @stage = :trailer if ended
    end

    # CRuby's buffer as zlib.c grows it without a block: 1024 bytes first,
    # then half the length so far (2048 at least, 16384 at most a step)
    def ob_grow
      unless @ob_live
        @ob_live = true
        @ob_len = 0
        @ob_cap = 1024
        @ob_avail = 1024
        return
      end
      if @ob_cap - @ob_len >= 16384
        @ob_avail = 16384
        return
      end
      inc = @ob_len / 2
      inc = 2048 if inc < 2048
      @ob_cap = @ob_len + inc
      @ob_avail = inc < 16384 ? inc : 16384
    end

    # Input past the end of the stream, after what the stream gave: CRuby's
    # zstream_passthrough_input
    def pass_rest
      pass(@buf)
      @buf = String.new
    end

    # `s` put in CRuby's buffer as it is (zstream_append_buffer), grown to
    # hold it when it has not the room
    def pass(s)
      return if s.empty?
      n = s.bytesize
      if !@ob_live
        @ob_live = true
        @ob_cap = n
        @ob_avail = 0
        @ob_len = 0
      elsif @ob_cap < @ob_len + n
        @ob_cap = @ob_len + n
        @ob_avail = 0
      else
        @ob_avail = @ob_avail >= n ? @ob_avail - n : 0
      end
      @ob_len += n
      @out << s
    end

    def ob_put(n)
      ob_grow unless @ob_live
      while n > @ob_avail
        n -= @ob_avail
        @ob_len += @ob_avail
        @ob_avail = 0
        ob_grow
      end
      @ob_len += n
      @ob_avail -= n
    end

    def written(out)
      ob_put(out.bytesize)
      @total_out += out.bytesize
      if @gzip
        @check = Zlib.crc32(out, @check)
      elsif !raw?
        @check = Zlib.adler32(out, @check)
      end
      @window << out
      @window = @window.byteslice(@window.bytesize - WINDOW, WINDOW) if @window.bytesize > WINDOW
      @out << out
    end

    # The checksum of the output, and in gzip its length, close the stream.
    def trailer
      size = raw? ? 0 : (@gzip ? 8 : 4)
      return if @buf.bytesize < size
      if @gzip
        sums = @buf.byteslice(0, 8).unpack("VV")
        raise DataError, "incorrect data check" unless sums[0] == @check
        raise DataError, "incorrect length check" unless sums[1] == @total_out & 0xffffffff
      elsif !raw?
        raise DataError, "incorrect data check" unless @buf.byteslice(0, 4).unpack("N")[0] == @check
      end
      @buf = @buf.byteslice(size, @buf.bytesize - size)
      @total_in -= @buf.bytesize
      @stage = :ended
    end
  end

  # The encoder lives in C (DeflateState) from Deflate.new to the end, as
  # libz's z_stream does under CRuby's: each call is one of CRuby's zstream
  # runs and answers what libz writes for it, the trailer and the checksum
  # included. This side writes the header with the first call and holds
  # what CRuby holds in its output buffer: what #<< and #params wrote
  # (answered by the next call), and with a block what has not filled the
  # buffer yet.
  class Deflate < ZStream
    def self.deflate(str, level = Zlib::DEFAULT_COMPRESSION)
      out = Zlib.raw_deflate(Zlib.__string(str), Zlib.__level(level), Zlib::MAX_WBITS)
      return out unless block_given?
      yield out
      nil
    end

    # window_bits as zlib takes them: 8..15 zlib, -9..-15 raw, 25..31 gzip
    # (16 + 9..15); anything else is a StreamError, as CRuby raises it.
    def initialize(level = Zlib::DEFAULT_COMPRESSION, window_bits = Zlib::MAX_WBITS,
                   mem_level = Zlib::DEF_MEM_LEVEL, strategy = Zlib::DEFAULT_STRATEGY)
      level = Zlib.__level(level)
      wbits = Zlib.__flush_mode(window_bits, Zlib::MAX_WBITS)
      Zlib.__option(mem_level, Zlib::DEF_MEM_LEVEL, 1, Zlib::MAX_MEM_LEVEL)
      Zlib.__strategy(strategy)
      unless (wbits >= -15 && wbits <= -9) || (wbits >= 8 && wbits <= 15) ||
             (wbits >= 25 && wbits <= 31)
        raise StreamError, "stream error"
      end
      @level = level
      @window_bits = wbits
      @z = DeflateState.new(level, wbits)
      @finished = false
      @closed = false
      @started = false
      @dict_adler = nil
      @pending = String.new
      @total_out = 0
    end

    # A copy deflates on from where this one is, as deflateCopy leaves it.
    def initialize_copy(other)
      super
      @z = DeflateState.new(@level, @window_bits)
      Zlib.__check_code(Native.deflater_copy(@z, other.__state))
      @pending = @pending.dup
    end

    def __state
      @z
    end

    # Back to the start of a stream, with the level it has now and the
    # window_bits it was made with.
    def reset
      raise Error, "stream is not ready" if @closed
      Native.deflater_reset(@z)
      @finished = false
      @started = false
      @dict_adler = nil
      @pending = String.new
      @total_out = 0
      nil
    end

    # Deflates without flushing; the output waits for the next call that
    # answers, as in CRuby's buffer.
    def <<(str)
      ready
      s = str.nil? ? "" : Zlib.__string(str)
      @pending << run(s, Zlib::NO_FLUSH, false) unless s.empty?
      self
    end

    # What this call wrote, with what #<< and #params wrote before it: nil
    # for the input is FINISH, as CRuby's. With a block, the output goes to
    # the block each time CRuby's buffer fills (16384 bytes), the input
    # still unread waiting while the block runs, and the rest at the end of
    # the stream; the call answers nil. So do #flush and #finish.
    def deflate(str = nil, mode = Zlib::NO_FLUSH)
      ready
      mode = Zlib.__flush_mode(mode, Zlib::NO_FLUSH)
      if str.nil?
        s = String.new
        mode = Zlib::FINISH
        go = true
      else
        s = Zlib.__string(str)
        go = mode != Zlib::NO_FLUSH || !s.empty?
      end
      return take(go ? run(s, mode, false) : String.new) unless block_given?
      hand(go, s, mode) { |c| yield c }
    end

    # A flush with nothing new since one as strong is a BufError, as zlib
    # answers Z_BUF_ERROR to a call that cannot make progress. Past finish,
    # a flush is a StreamError, as is #deflate.
    def flush(mode = Zlib::SYNC_FLUSH)
      ready
      mode = Zlib.__flush_mode(mode, Zlib::SYNC_FLUSH)
      go = mode != Zlib::NO_FLUSH
      return take(go ? run(String.new, mode, false) : String.new) unless block_given?
      hand(go, String.new, mode) { |c| yield c }
    end

    # A deflation that fails (Zlib::Error) before the encoder takes the
    # input leaves the stream as it was, not finished, with what it held:
    # nothing is written down here before the native call answers. Memory
    # running out after that loses output, so the stream is broken
    # (MemError, then StreamError) rather than continued with a hole.
    def finish
      ready
      return take(run(String.new, Zlib::FINISH, false)) unless block_given?
      hand(true, String.new, Zlib::FINISH) { |c| yield c }
    end

    # A new level (and strategy, accepted and unused) from here on, as
    # deflateParams: when the level moves between stored, fast (1-3) and
    # lazy (4-9) matching, the input so far is compressed at the old one,
    # and that output comes ahead of what the next call answers.
    def params(level, strategy)
      ready
      level = Zlib.__level(level)
      Zlib.__strategy(strategy)
      out = Native.deflater_params(@z, level)
      Zlib.__raise_code("stream error") if out.nil?
      @total_out += out.bytesize
      @pending << out
      @level = level
      nil
    end

    # A preset dictionary, as deflateSetDictionary: its strings are matched
    # into. A zlib stream takes it before its first call and names it in its
    # header (FDICT and the dictionary's adler32); raw deflate takes it
    # wherever a block ends; gzip never.
    def set_dictionary(dict)
      ready
      s = Zlib.__string(dict)
      raise StreamError, "stream error" if gzip?
      Zlib.__check_code(Native.deflater_dictionary(@z, s, raw? ? 0 : 1))
      @dict_adler = Zlib.adler32(s, @dict_adler || 1) unless raw? || s.empty?
      dict
    end

    # The checksum of the input libz has read: adler32 for zlib (the
    # dictionary's until the first call), crc32 for gzip
    def adler
      ready
      Native.deflater_info(@z, 2)
    end

    # The input libz has not read: what a call whose block broke out left,
    # which the next call reads first
    def avail_in
      Native.deflater_info(@z, 6)
    end

    # The room left in CRuby's output buffer, which #<< and #params fill and
    # a call that answers hands over
    def avail_out
      Native.deflater_info(@z, 5)
    end

    # Room for `size` more bytes in the buffer: where it fills decides how
    # the output comes in pieces (with a block) and where libz's flush
    # markers fall, as in CRuby
    def avail_out=(size)
      ready
      Native.deflater_set_avail(@z, Zlib.__avail_size(size))
      size
    end

    # The input libz has not read, taken out of the stream
    def flush_next_in
      Native.deflater_take_in(@z)
    end

    # The output libz has written, the header included; what it still owes
    # (#params, a block's hand-over) counts once a call hands it over
    def total_out
      ready
      @total_out
    end

    # libz's guess at the input from the first block it wrote: TEXT or BINARY
    def data_type
      ready
      Native.deflater_info(@z, 4)
    end

    # Output written and not handed over yet (#<<'s and #params')
    def flush_next_out
      take(String.new)
    end

    # The input libz has read, a dictionary's included
    def total_in
      ready
      Native.deflater_info(@z, 3)
    end

    def finished?
      ready
      @finished
    end

    def close
      ready
      Native.deflater_end(@z)
      @pending = String.new   # CRuby's buffer goes with the stream
      @closed = true
      nil
    end

    def closed?
      @closed
    end

    alias stream_end? finished?
    alias ended? closed?
    alias end close

    private

    # After #close every call but #closed?, the avail_ counts and the
    # flush_next_ ones is refused, as CRuby's.
    def ready
      raise Error, "stream is not ready" if @closed
    end

    # One zstream run: `s` through the encoder for `mode`, the header before
    # the first output.
    def run(s, mode, block)
      prefix = @started ? String.new : header
      out = Native.deflater_run(@z, s, mode, prefix, block ? 1 : 0)
      Zlib.__raise_code(Native.last_error) if out.nil?
      @total_out += out.bytesize
      @started = true
      @finished = Native.deflater_info(@z, 1) == 1
      out
    end

    # The call's answer: everything CRuby's buffer holds, which it hands
    # over and drops.
    def take(out)
      Native.deflater_detach(@z)
      return out if @pending.empty?
      s = @pending
      @pending = String.new
      s << out
      s
    end

    # With a block, a run stops each time CRuby's buffer fills; the buffer
    # goes to the block, emptied before the block runs, and the run goes on
    # with the input it had not read. A block that breaks leaves that input
    # and libz's pending output for the next call, as CRuby's does. Once the
    # stream is finished the rest goes to the block too.
    def hand(go, s, mode)
      if go
        @pending << run(s, mode, true)
        while Native.deflater_info(@z, 0) == 1
          chunk = @pending
          @pending = String.new
          yield chunk
          @pending << run(String.new, mode, true)
        end
      end
      yield take(String.new) if @finished
      nil
    end

    # The window_bits of zlib: negative raw deflate, +16 gzip, +32 either
    # (zlib when writing).
    def raw?
      @window_bits < 0
    end

    def gzip?
      @window_bits >= 24 && @window_bits < 40
    end

    # libz's headers, written with the first call: a gzip one with no mtime,
    # XFL 2 at level 9 and 4 below level 2, OS Unix; a zlib one whose FLG
    # carries the level (and FDICT with the dictionary's adler32 after it).
    def header
      return String.new if raw?
      lv = @level < 0 ? 6 : @level
      if gzip?
        xfl = lv == 9 ? 2 : (lv < 2 ? 4 : 0)
        return [0x1f, 0x8b, 8, 0, 0, 0, 0, 0, xfl, Zlib::OS_CODE].pack("C*")
      end
      bits = @window_bits & 15
      bits = 9 if bits < 9
      cmf = 8 + ((bits - 8) << 4)
      flg = ((lv < 2 ? 0 : lv < 6 ? 1 : lv == 6 ? 2 : 3) << 6) | (@dict_adler ? 0x20 : 0)
      flg += 31 - ((cmf << 8) | flg) % 31
      return [cmf, flg, @dict_adler].pack("CCN") if @dict_adler
      [cmf, flg].pack("CC")
    end
  end

  # GzipReader / GzipWriter over a whole file. CRuby's take an IO; these take
  # a path or an IO, because the block form on a path is what nearly every
  # caller writes and the IO form is one read away.
  class GzipReader < GzipFile
    include Enumerable

    # The block's value is carried in a local rather than left as the value of
    # `begin ... ensure ... end`. Both are the same Ruby; the second form is
    # one spinel gets wrong today -- a yielding method whose TAIL is a begin/
    # ensure has its return type pinned by the first call site, so a second
    # call with a block of another type reads the first one's slot. Minimal:
    #   def run; begin; yield 7; ensure; nil; end; end
    #   p run { |x| x == 7 }   #=> true
    #   p run { |x| x * 3 }    #=> true, where CRuby says 21
    def self.open(path)
      r = new(File.open(path, "rb"))
      return r unless block_given?
      result = nil
      begin
        result = yield r
      ensure
        r.close
      end
      result
    end

    # GzipReader.wrap(io) { |gz| ... }: as open, over an IO it is handed
    def self.wrap(io)
      gz = new(io)
      return gz unless block_given?
      result = nil
      begin
        result = yield gz
      ensure
        gz.close unless gz.closed?
      end
      result
    end

    # What the members of `io`, one after another, hold: a binary String, or
    # with a block nil, once it was handed each line.
    def self.zcat(io)
      out = String.new
      gz = new(io)
      while true
        if block_given?
          gz.each { |line| yield line }
        else
          out << gz.read.b
        end
        rest = gz.unused
        break if rest.nil?
        gz = new(Member.new(rest))
      end
      block_given? ? nil : out
    end

    # What #zcat reads a member after the first from: the bytes left
    class Member
      def initialize(bytes)
        @bytes = bytes
        @at = 0
      end

      def read(n = nil)
        return nil if n && @at >= @bytes.bytesize
        s = @bytes.byteslice(@at, n || @bytes.bytesize - @at)
        @at += s.bytesize
        s
      end
    end

    # The header is read and checked at once, as CRuby's; the rest of the
    # stream is inflated on first use and read from memory: @data
    # is what is left to read (with what #ungetc pushed back in front of
    # @at), @at the read index into it, @pos the position CRuby reports
    # (bytes read less bytes pushed back: -1 after an ungetbyte at the start).
    # CRuby's options (external_encoding:, internal_encoding:, encoding:) are
    # taken and not modelled: the stream reads as the package's Strings do
    # What it reads a character, a line or the whole of is text, in the
    # external encoding (UTF-8 unless one is given); a read of a number of
    # bytes is binary.
    def initialize(io, external_encoding: nil, **options)
      @io = io
      @enc = external_encoding.nil? ? Encoding::UTF_8 : Encoding.find(external_encoding)
      @raw = nil
      @used = 0
      @inflated = nil
      @data = nil
      @at = 0
      @pos = 0
      @lineno = 0
      @closed = false
      @finished = false
      @sync = false
      # the furthest @pos before bytes were pushed back
      @top = 0
      @head = String.new
      __check_header
      # where the member's data starts in the IO: rewind goes back there, the
      # header being read once
      @start = io.respond_to?(:pos) ? io.pos : 0
    end

    def __check_header
      __head(10, "not in gzip format")
      magic = @head.getbyte(0) == 0x1f && @head.getbyte(1) == 0x8b
      raise Zlib::GzipFile::Error, "not in gzip format" unless magic
      how = @head.getbyte(2)
      raise Zlib::GzipFile::Error, "unsupported compression method #{how}" if how != 8
      flags = @head.getbyte(3)
      raise Zlib::GzipFile::Error, "multi-part gzip file is not supported" if flags & 2 != 0
      raise Zlib::GzipFile::Error, "encrypted gzip file is not supported" if flags & 0x20 != 0
      if flags & 0xc0 != 0   # (a signed char in CRuby)
        raise Zlib::GzipFile::Error, "unknown flags 0x#{(flags < 128 ? flags & 0xc0 : 0xffffff00 | (flags & 0xc0)).to_s(16)}"
      end
      if flags & 4 != 0
        __head(2)
        __head(@head.getbyte(10) | (@head.getbyte(11) << 8))
      end
      __head_string if flags & 8 != 0
      __head_string if flags & 16 != 0
    end

    # `n` bytes more of the header
    def __head(n, short = "unexpected end of file")
      while n > 0
        s = @io.read(n)
        raise Zlib::GzipFile::Error, short if s.nil? || s.empty?
        @head << s.b
        n -= s.bytesize
      end
    end

    # a name or a comment, up to its NUL
    def __head_string
      __head(1)
      __head(1) until @head.getbyte(@head.bytesize - 1) == 0
    end

    def __open_check
      raise Zlib::GzipFile::Error, "closed gzip stream" if @closed
    end

    def data
      __open_check
      if @inflated.nil?
        @inflated = Zlib.inflate_member(__raw, true)
        @used = Native.inflate_used
      end
      @data ||= @inflated
    end

    # the compressed bytes, read once
    def __raw
      @raw ||= @head + (@io.read || "").b
    end

    # bytes taken from the read index on
    def __take(n)
      out = data.byteslice(@at, n)
      @at += out.bytesize
      @pos += out.bytesize
      out
    end

    def external_encoding
      @enc
    end

    def __text(s)
      s.force_encoding(@enc)
    end

    # A caller's buffer keeps the encoding it has.
    def __fill(outbuf, s)
      enc = outbuf.encoding
      outbuf.replace(s)
      outbuf.force_encoding(enc)
      outbuf
    end

    def read(len = nil, outbuf = nil)
      raise ArgumentError, "negative length #{len} given" if len && len < 0
      d = data
      if @at >= d.bytesize && !len.nil? && len > 0
        outbuf.replace("") if outbuf
        return nil
      end
      s = len.nil? ? __take(d.bytesize - @at) : __take(len)
      return __fill(outbuf, s) if outbuf
      len.nil? && !s.empty? ? __text(s) : s
    end

    def readpartial(maxlen, outbuf = nil)
      raise ArgumentError, "negative length #{maxlen} given" if maxlen < 0
      d = data
      if maxlen == 0
        return String.new unless outbuf
        outbuf.replace("")
        return outbuf
      end
      if @at >= d.bytesize
        outbuf.replace("") if outbuf
        raise EOFError, "end of file reached"
      end
      s = __take(maxlen)
      outbuf ? __fill(outbuf, s) : s
    end

    def eof?
      @at >= data.bytesize
    end
    alias eof eof?

    def pos
      __open_check
      @pos
    end
    alias tell pos

    def lineno
      __open_check
      @lineno
    end

    def lineno=(n)
      @lineno = n
    end

    # back to the start of the stream, what #ungetc pushed back dropped
    def rewind
      __open_check
      @io.seek(@start, IO::SEEK_SET) if @io.respond_to?(:seek)
      @data = @inflated
      @at = 0
      @pos = 0
      @top = 0
      @lineno = 0
      0
    end

    def getbyte
      d = data
      return nil if @at >= d.bytesize
      b = d.getbyte(@at)
      @at += 1
      @pos += 1
      b
    end

    def readbyte
      b = getbyte
      raise EOFError, "end of file reached" if b.nil?
      b
    end

    # the next character: a UTF-8 sequence, or one byte where it is broken
    def getc
      d = data
      return nil if @at >= d.bytesize
      __text(__take(@enc == Encoding::BINARY ? 1 : __utf8_len(d, @at)))
    end

    # the length of the well-formed UTF-8 character at `at`, or 1: the second
    # byte's range depends on the lead (no overlong forms, no surrogates,
    # nothing past U+10FFFF), the others are 80..BF -- as CRuby reads one
    def __utf8_len(d, at)
      b = d.getbyte(at)
      return 1 if b < 0xc2 || b > 0xf4
      n = b >= 0xf0 ? 4 : (b >= 0xe0 ? 3 : 2)
      return 1 if at + n > d.bytesize
      lo = 0x80
      hi = 0xbf
      if b == 0xe0 then lo = 0xa0
      elsif b == 0xed then hi = 0x9f
      elsif b == 0xf0 then lo = 0x90
      elsif b == 0xf4 then hi = 0x8f
      end
      c1 = d.getbyte(at + 1)
      return 1 if c1 < lo || c1 > hi
      i = 2
      while i < n
        c = d.getbyte(at + i)
        return 1 if c < 0x80 || c > 0xbf
        i += 1
      end
      n
    end

    def readchar
      c = getc
      raise EOFError, "end of file reached" if c.nil?
      c
    end

    def each_byte
      return enum_for(:each_byte) unless block_given?
      while (b = getbyte)
        yield b
      end
      nil
    end

    def each_char
      return enum_for(:each_char) unless block_given?
      while (c = getc)
        yield c
      end
      nil
    end

    # gets(sep = $/, limit = nil, chomp: false): a lone Integer is the limit;
    # sep "" reads a paragraph (and skips the newlines after it), nil the rest
    def gets(sep = $/, limit = nil, chomp: false)
      if sep.is_a?(Integer)
        limit = sep
        sep = $/
      end
      d = data
      return nil if @at >= d.bytesize
      para = sep == ""
      if para
        while @at < d.bytesize && d.getbyte(@at) == 10
          @at += 1
          @pos += 1
        end
        return nil if @at >= d.bytesize
        i = d.byteindex("\n\n", @at)
        e = i ? i + 2 : d.bytesize
      elsif sep.nil?
        e = d.bytesize
      else
        i = d.byteindex(sep.b, @at)
        e = i ? i + sep.bytesize : d.bytesize
      end
      if limit && limit >= 0 && @at + limit < e
        # a limit inside a character takes the whole of it
        e = @at + limit
        if limit > 0 && @enc != Encoding::BINARY
          e += 1 while e < d.bytesize && d.getbyte(e) & 0xc0 == 0x80
        end
      end
      line = __text(__take(e - @at))
      while para && @at < d.bytesize && d.getbyte(@at) == 10
        @at += 1
        @pos += 1
      end
      @lineno += 1
      return line unless chomp
      para ? line.chomp("") : (sep ? line.chomp(sep) : line)
    end

    def readline(sep = $/, limit = nil, chomp: false)
      l = gets(sep, limit, chomp: chomp)
      raise EOFError, "end of file reached" if l.nil?
      l
    end

    def each(sep = $/, limit = nil, chomp: false)
      return enum_for(:each) unless block_given?   # (enum_for with arguments is refused: the Enumerator uses the defaults)
      while (l = gets(sep, limit, chomp: chomp))
        yield l
      end
      self
    end
    alias each_line each

    def readlines(sep = $/, limit = nil, chomp: false)
      out = []
      while (l = gets(sep, limit, chomp: chomp))
        out << l
      end
      out
    end

    # push a String's bytes (an Integer: that character, or that byte) back
    # in front of the read position; the reported position goes back too
    def ungetc(c)
      return ungetbyte(c) if c.is_a?(Integer)   # an Integer is a byte, as CRuby's
      unless c.respond_to?(:to_str)
        raise TypeError, "no implicit conversion of #{c.nil? ? "nil" : c.class} into String"
      end
      __unget(c.to_str)
      nil
    end

    def ungetbyte(c)
      raise TypeError, "no implicit conversion from nil to integer" if c.nil?
      __unget(c.is_a?(String) ? c.byteslice(0, 1) : (Zlib.__flush_mode(c, 0) & 0xff).chr)
      nil
    end

    def __unget(s)
      d = data
      @top = @pos if @pos > @top
      @data = d.byteslice(0, @at) + s.b + d.byteslice(@at, d.bytesize - @at)
      @pos -= s.bytesize
    end

    # the CRC-32 of what was read so far
    def crc
      __open_check
      n = @pos > @top ? @pos : @top
      n > 0 ? Zlib.crc32(@inflated.byteslice(0, n)) : 0
    end

    # The input past the member's end once all of it was read, nil before
    # and when there is none. The whole input is read here, where CRuby has
    # read 2048 bytes at a time: the IO's position goes with it either way.
    def unused
      return nil if @closed || !eof?
      return nil if @used >= __raw.bytesize
      __raw.byteslice(@used, __raw.bytesize - @used)
    end

    # The header's fields: the modification time, the name and comment if it
    # carries them, the OS it was written on, and the level its XFL implies
    def mtime
      Time.at(__hbyte(4) | (__hbyte(5) << 8) | (__hbyte(6) << 16) | (__hbyte(7) << 24))
    end

    def os_code
      __hbyte(9)
    end

    def level
      xfl = __hbyte(8)
      xfl == 2 ? Zlib::BEST_COMPRESSION : (xfl == 4 ? Zlib::BEST_SPEED : Zlib::DEFAULT_COMPRESSION)
    end

    def orig_name
      __hstring(8)
    end

    def comment
      __hstring(16)
    end

    def __hbyte(i)
      raise Zlib::GzipFile::Error, "closed gzip stream" if @closed
      __raw.getbyte(i) || 0
    end

    # the NUL-ended field a header flag (8 name, 16 comment) announces, or nil
    def __hstring(flag)
      __open_check
      r = __raw
      flags = __hbyte(3)
      return nil if flags & flag == 0
      at = 10
      at += 2 + __hbyte(10) + (__hbyte(11) << 8) if flags & 4 != 0
      if flag == 16 && flags & 8 != 0
        at += 1 while at < r.bytesize && r.getbyte(at) != 0
        at += 1
      end
      e = at
      e += 1 while e < r.bytesize && r.getbyte(e) != 0
      r.byteslice(at, e - at)
    end

    def to_io
      @io
    end

    def sync
      @sync
    end

    def sync=(v)
      @sync = v ? true : false
      v
    end

    def closed?
      @closed
    end

    # done with the stream; the IO stays open, and is the answer
    def finish
      __open_check
      @closed = true
      @finished = true
      @io
    end

    # closes the IO too, unless #finish already ended the stream (then a no-op)
    def close
      return nil if @closed
      @closed = true
      @io.close if @io.respond_to?(:close)
      @io
    end
  end

  class GzipWriter < GzipFile
    def self.open(path, level = Zlib::DEFAULT_COMPRESSION)
      w = new(File.open(path, "wb"), level)
      return w unless block_given?
      result = nil
      begin
        result = yield w
      ensure
        w.close
      end
      result
    end

    # GzipWriter.wrap(io, level) { |gz| ... }: as open, over an IO it is handed
    def self.wrap(io, level = Zlib::DEFAULT_COMPRESSION)
      gz = new(io, level)
      return gz unless block_given?
      result = nil
      begin
        result = yield gz
      ensure
        gz.close unless gz.closed?
      end
      result
    end

    # The member's header and trailer are written here, around a raw DEFLATE
    # stream, so the header can carry what CRuby's does: the mtime (the time
    # the first write went out unless #mtime= set one; 0 means none), the
    # name and comment, XFL for the best/fastest levels, and the OS.
    def initialize(io, level = Zlib::DEFAULT_COMPRESSION, strategy = nil, **options)
      @io = io
      @level = Zlib.__level(level)
      Zlib.__strategy(strategy)
      @z = DeflateState.new(@level, -Zlib::MAX_WBITS)
      @mtime = nil
      @orig_name = nil
      @comment = nil
      @header = false
      @crc = 0
      @size = 0
      @closed = false
      @finished = false
      @ended = false     # the member's last block and footer are made
      @unsent = String.new
      @flush_owed = false
      @sync = false
    end

    # a header field as written: a copy, up to its first NUL (the format ends
    # it there), as CRuby's
    def __field(s)
      f = s.to_s.dup
      i = f.index("\0")
      i ? f[0, i] : f
    end

    def mtime=(t)
      __before_header
      @mtime = t.to_i
      t
    end

    def orig_name=(s)
      __before_header
      @orig_name = __field(s)
      s
    end

    def comment=(s)
      __before_header
      @comment = __field(s)
      s
    end

    def mtime
      __open_check
      Time.at(@mtime || 0)
    end

    def orig_name
      __open_check
      @orig_name && @orig_name.dup
    end

    def comment
      __open_check
      @comment && @comment.dup
    end

    def level
      __open_check
      @level
    end

    def os_code
      __open_check
      Zlib::OS_CODE
    end

    # the CRC-32 and the length of what was written so far
    def crc
      __open_check
      @crc
    end

    def pos
      __open_check
      @size
    end
    alias tell pos

    def __open_check
      raise Zlib::GzipFile::Error, "closed gzip stream" if @closed
    end

    def __before_header
      __open_check
      raise Zlib::GzipFile::Error, "header is already written" if @header
    end

    # The member's header, the first time: CRuby puts it in its output
    # buffer ahead of the deflate output, and the IO gets both in one write.
    def __header
      return String.new if @header
      @mtime = Time.now.to_i if @mtime.nil?
      t = @mtime
      flags = (@orig_name ? 8 : 0) | (@comment ? 16 : 0)
      xfl = @level == Zlib::BEST_COMPRESSION ? 2 : (@level == Zlib::BEST_SPEED ? 4 : 0)
      h = [0x1f, 0x8b, 8, flags, t & 0xff, (t >> 8) & 0xff, (t >> 16) & 0xff, (t >> 24) & 0xff,
           xfl, Zlib::OS_CODE].pack("C*")
      h << @orig_name.b << "\0" if @orig_name
      h << @comment.b << "\0" if @comment
      Native.deflater_appended(@z, h.bytesize)
      @header = true
      h
    end

    # One zstream run of the member's raw deflate stream, its output after
    # `out`; nothing goes to the IO here.
    def __run(out, s, mode)
      body = Native.deflater_run(@z, s, mode, String.new, 0)
      Zlib.__raise_code(Native.last_error) if body.nil?
      out << body
    end

    # What CRuby's buffer holds goes to the IO in one write. Output is made
    # into @unsent and leaves it only once the IO took it: a write the IO
    # refuses (or a native call that fails) keeps it, header and all, and
    # the next call writes it ahead of its own, so the member stays whole.
    # (CRuby drops it, and its member has a hole or no header.)
    # With sync on, the IO is flushed after the write it took; a flush that
    # failed is owed (@flush_owed) and done first next time, the bytes not
    # sent again. `pay` false leaves an owed flush to the caller's own.
    def __write_out(pay = true)
      Native.deflater_detach(@z)
      unless @unsent.empty?
        @io.write(@unsent)
        @unsent = String.new
        @flush_owed ||= @sync && @io.respond_to?(:flush)   # an owed flush stays owed
      end
      __pay_flush if pay
    end

    # An owed IO flush, done before a write takes its input: one that fails
    # again leaves the input untaken, so a retry does not add it twice.
    def __pay_flush
      return unless @flush_owed
      @io.flush
      @flush_owed = false
    end

    # Answers how many bytes it wrote. With sync on, each write is deflated
    # with SYNC_FLUSH, as CRuby's.
    def write(*strs)
      size = 0
      strs.each { |str| size += __write(str) }
      size
    end

    def __write(str)
      __open_check
      s = str.to_s
      __pay_flush
      @unsent << __header
      __run(@unsent, s, @sync ? Zlib::SYNC_FLUSH : Zlib::NO_FLUSH) if !s.empty? || @sync
      @crc = Zlib.crc32(s, @crc)
      @size += s.bytesize
      __write_out
      s.bytesize
    end

    def <<(str)
      __write(str)
      self
    end

    # Writes to the IO what was written so far, as a block that ends on a
    # byte: a reader of the IO can inflate it before the end.
    def flush(mode = Zlib::SYNC_FLUSH)
      __open_check
      mode = Zlib.__flush_mode(mode, Zlib::SYNC_FLUSH)
      @unsent << __header
      __run(@unsent, String.new, mode) unless mode == Zlib::NO_FLUSH
      __write_out(@sync)   # sync off: the flush below is the owed one too
      if @io.respond_to?(:flush)
        @io.flush
        @flush_owed = false
      end
      self
    end

    # A line for each argument, an Array's elements each their own.
    def puts(*args)
      __write("\n") if args.empty?
      args.each { |a| __puts(a, []) }
      nil
    end

    # `within` holds the Arrays being written, to stop at one inside itself
    def __puts(a, within)
      list = a.is_a?(Array) ? a : (a.respond_to?(:to_ary) ? a.to_ary : nil)
      if list.nil?
        s = a.to_s
        return __write(s.end_with?("\n") ? s : "#{s}\n")
      end
      return __write("[...]\n") if within.any? { |w| w.equal?(list) }
      within.push(list)
      list.each { |e| __puts(e, within) }
      within.pop
      0
    end

    def print(*args)
      args.each { |a| __write(a) }
      nil
    end

    def printf(fmt = (raise ArgumentError, "too few arguments"), *args)
      __write(format(fmt, *args))
      nil
    end

    def putc(c)
      raise TypeError, "no implicit conversion from nil to integer" if c.nil?
      __write(c.is_a?(String) ? c.byteslice(0, 1) : (Zlib.__flush_mode(c, 0) & 0xff).chr)   # one byte, as CRuby's
      c
    end

    def to_io
      @io
    end

    # with sync on, each write is flushed through (Zlib::SYNC_FLUSH)
    def sync
      @sync
    end

    def sync=(v)
      @sync = v ? true : false
      v
    end

    def closed?
      @closed
    end

    # the member's end, without closing the IO, which is the answer. The end
    # is made once: a finish the IO refused, or whose IO flush failed after
    # the write was taken, only writes what is still unsent when tried again.
    def finish
      __open_check
      unless @ended
        @unsent << __header
        __run(@unsent, String.new, Zlib::FINISH)
        @unsent << [@crc, @size & 0xffffffff].pack("VV")
        @ended = true
      end
      __write_out
      Native.deflater_end(@z)
      @closed = true
      @finished = true
      @io
    end

    # finishes the member and closes the IO, which is the answer; a no-op
    # after #finish or another #close
    def close
      return nil if @finished
      finish
      @io.close if @io.respond_to?(:close)
      @io
    end
  end
end

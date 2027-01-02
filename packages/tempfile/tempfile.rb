# Spinel bundled `tempfile` -- a file with a unique name, opened for
# reading and writing, and removed when the program is done with it.
#
# `create` WITH A BLOCK IS THE FORM TO REACH FOR, as CRuby's own
# documentation says: the block is the file's lifetime written down, and
# the file is gone when it ends.
#
# `new` AND `open` HAND BACK A TEMPFILE, which keeps its file until
# `close!` or `unlink`, or until the program exits. CRuby removes a
# dropped Tempfile's file from a finalizer when the object is collected,
# and again at exit for any still alive; spinel has no
# `ObjectSpace.define_finalizer`, so the exit sweep is the whole of it
# here. The files removed are the same ones by the time the program
# ends -- only a Tempfile the program drops without `close!` keeps its
# file longer than it would under CRuby. A forked child removes nothing
# its parent made, as CRuby's finalizer checks the pid.
#
# A Tempfile is not a File, as CRuby's is not (it delegates to one): the
# IO methods below are forwarded to the File it holds, and `to_io`
# answers that File, which is how `$stdout.reopen(tempfile)` finds it.
# Enumerable is mixed in here, where CRuby reaches it through the File, so
# `is_a?(Enumerable)` answers true and not false.
#
# THE EXCLUSIVE CREATE IS THE POINT, not the unique name. The name is
# guessable -- it carries the date, the pid and 32 bits of `rand`, the
# same shape CRuby's `Dir::Tmpname` builds -- so what keeps a caller
# from being handed a file someone else prepared is O_EXCL, which the
# File::EXCL flag asks for: a name that already exists is an
# Errno::EEXIST and another attempt, never a handle onto their file.
#
# OPTIONS. `mode:` is CRuby's extra integer open flags, ORed with
# RDWR|CREAT|EXCL as CRuby does (so a String mode is a NoMethodError
# there too); `encoding:` is passed to File.open; `binmode:` is applied
# with #binmode once the file is open. `external_encoding:` is `encoding:`'s
# other name and `flags:` joins `mode:`, as File.open reads them. Any other
# option is ignored, as File.open ignores the ones it does not know (a
# `textmode:` changes nothing on POSIX). `create(anonymous: true)` is the
# create-then-unlink CRuby falls back to where O_TMPFILE is missing; the
# descriptor is rewrapped as `File.new(fd, path: "#{tmpdir}/")`, as CRuby
# does. An `encoding:` other than UTF-8 or
# ASCII-8BIT is not kept (spinel's Strings are one or the other):
# #external_encoding answers UTF-8 for it.
#
# ONE MORE DIVERGENCE WORTH NAMING. CRuby's block form asks
# `File.identical?(file, file.path)` before it unlinks, so a block that
# renamed something else onto its own temp path does not have that
# other file removed underneath it. `File.identical?` here takes two
# paths and not an open file, so the question cannot be put; this
# closes and then unlinks by name. Reaching the difference takes a
# block that replaced its own temp file, which is not an accident a
# caller has.
require "tmpdir"

class Tempfile
  # over #each: CRuby's reaches Enumerable's methods through the File
  include Enumerable
  VERSION = "0.3.1"

  # CRuby's Dir::Tmpname retry bound, and the same one packages/tmpdir
  # uses for directories.
  MAX_TRY = 10000

  # The paths of the files `new` made and nothing has unlinked yet, each
  # with the pid that made it. Paths and not the Tempfiles, so a dropped
  # Tempfile is still collected and its descriptor closed.
  # Threads share it: each use stands between Lock__.lock and Lock__.unlock,
  # with no call of a method in it (sp_sched_table_lock).
  @@pending = {}

  module Lock__
    native_func :lock,   [], :void, "sp_sched_table_lock"
    native_func :unlock, [], :void, "sp_sched_table_unlock"
  end
  private_constant :Lock__

  # Registered when the package loads, so it runs after every at_exit the
  # program sets up from then on (handlers run newest first), as CRuby's
  # finalizers run after them all. One set up before `require "tempfile"`
  # runs after the sweep.
  at_exit do
    Lock__.lock
    pending = @@pending.dup
    Lock__.unlock
    pending.each do |path, pid|
      next unless pid == Process.pid
      begin
        File.unlink(path)
      rescue Errno::ENOENT
        # Removed or renamed by the program. Nothing left to do.
      end
    end
  end

  # Tempfile.open("x") { |t| ... } is Tempfile.new with a block that the
  # file is closed after, but NOT removed: CRuby leaves that to the
  # finalizer, and so to the exit sweep here. It answers the block's value;
  # without a block, the Tempfile.
  def self.open(basename = "", tmpdir = nil, max_try: nil, binmode: false, perm: 0600, mode: 0, encoding: nil, **options)
    tempfile = new(basename, tmpdir, max_try: max_try, binmode: binmode, perm: perm, mode: mode, encoding: encoding, **options)
    return tempfile unless block_given?
    begin
      yield tempfile
    ensure
      tempfile.close
    end
  end

  # `perm:` is accepted and IGNORED, which is what CRuby does with it: its
  # own create sets `opts[:perm] = 0600` after merging the caller's options,
  # so the file is owner-only whatever the caller asked for. Honouring it
  # here would hand a caller a group- or world-readable temp file out of a
  # method whose whole contract is that nobody else can open it, and would
  # answer differently from CRuby for the same program.
  def self.create(basename = "", tmpdir = nil, max_try: nil, binmode: false, perm: 0600, mode: 0,
                  encoding: nil, anonymous: false, **options, &block)
    encoding ||= options[:external_encoding]
    mode |= options[:flags] || 0
    file = create_file(basename, tmpdir, max_try, binmode, mode, encoding)
    if anonymous
      # Gone from the directory before anyone sees it: only this
      # descriptor reaches the data, and closing it is the cleanup. A
      # name someone else removed first is an error for the caller, and
      # the descriptor is closed then rather than left to the exit (there
      # is no finalizer here to close it, as CRuby's would).
      begin
        File.unlink(file.path)
      rescue SystemCallError
        file.close
        raise
      end
      # rewrapped as CRuby does: the descriptor, named "#{tmpdir}/"
      # (the first handle disowns the descriptor, or collecting it would
      # close the new one's)
      dir = File.dirname(file.path)
      file.autoclose = false
      file = File.new(file.fileno, "w+", path: "#{dir}/")
      return file unless block
      begin
        return yield(file)
      ensure
        file.close unless file.closed?
      end
    end
    return file unless block

    path = file.path
    begin
      yield file
    ensure
      # CLOSE AND UNLINK, BOTH IN THE ENSURE. A block that raised still
      # holds an open descriptor and still has a file on disk, and a
      # test suite that leaks one per assertion runs a machine out of
      # both. A caller that closed the file itself is the ordinary case
      # and not an error.
      file.close unless file.closed?
      begin
        File.unlink(path)
      rescue Errno::ENOENT
        # The block removed or renamed it. Nothing left to do.
      end
    end
  end

  # The open File for a new, unique, owner-only file: what create and new
  # both start from.
  def self.create_file(basename, tmpdir, max_try, binmode, mode = 0, encoding = nil)
    prefix, suffix = split_basename(basename)
    parent = tmpdir ? File.path(tmpdir) : Dir.tmpdir
    raise ArgumentError, "empty parent path" if parent.empty?

    tries = max_try || MAX_TRY
    tries = 1 if tries < 1   # the first name is always tried, as in CRuby

    # CREAT so the open creates, RDWR so the caller can read back what it
    # wrote -- a temp file written and then handed to something that
    # reads it is the ordinary use -- and EXCL so it cannot be a file
    # that was already there. The caller's flags are ORed in, as CRuby's
    # `mode |= File::RDWR|File::CREAT|File::EXCL` does.
    flags = mode | File::RDWR | File::CREAT | File::EXCL
    date = Time.now.strftime("%Y%m%d")

    file = nil
    i = 0
    while i < tries
      # CRuby appends the counter only from the second attempt, so the
      # common case is the name without one.
      counter = i == 0 ? "" : "-#{i}"
      path = File.join(parent, "#{prefix}#{date}-#{Process.pid}-" \
                               "#{rand(0x100000000).to_s(36)}#{counter}#{suffix}")
      begin
        file = encoding ? File.open(path, flags, 0600, encoding: encoding) : File.open(path, flags, 0600)
        break
      rescue Errno::EEXIST
        i += 1
      end
    end
    raise Errno::EEXIST, "cannot generate temporary file name" if file.nil?
    file.binmode if binmode
    file
  end

  # `"probe"` or `%w[probe .img]` -- CRuby accepts either, and the array
  # form is how a caller asks for a SUFFIX, which matters when whatever
  # reads the file back looks at its extension.
  # Each part must be a String (or convert to one with #to_str), as
  # CRuby's Dir::Tmpname checks, and loses any "/" so the name stays in
  # the directory it was asked for.
  def self.split_basename(basename)
    if basename.is_a?(Array)
      prefix = basename.length > 0 ? basename[0] : nil
      suffix = basename.length > 1 ? basename[1] : nil
    else
      prefix = basename
      suffix = nil
    end
    pre = String.try_convert(prefix)
    raise ArgumentError, "unexpected prefix: #{prefix.inspect}" if pre.nil?
    suf = ""
    unless suffix.nil?
      suf = String.try_convert(suffix)
      raise ArgumentError, "unexpected suffix: #{suffix.inspect}" if suf.nil?
    end
    [pre.delete("/"), suf.delete("/")]
  end

  # `perm:` is accepted and ignored, as create's is.
  def initialize(basename = "", tmpdir = nil, max_try: nil, binmode: false, perm: 0600, mode: 0, encoding: nil, **options)
    encoding ||= options[:external_encoding]
    mode |= options[:flags] || 0
    @tmpfile = Tempfile.create_file(basename, tmpdir, max_try, binmode, mode, encoding)
    @binmode = binmode
    # what #open reopens with: the caller's flags and RDWR, without the
    # CREAT|EXCL that only the first open needs (CRuby keeps @mode and
    # @opts the same way)
    @mode = mode | File::RDWR
    @encoding = encoding
    @unlinked = false
    path = @tmpfile.path
    pid = Process.pid
    Lock__.lock
    @@pending[path] = pid
    Lock__.unlock
  end

  # The path, or nil once the file is unlinked.
  def path
    @unlinked ? nil : @tmpfile.path
  end

  # Remove the file now, answering true. The Tempfile stays open and
  # usable; only its name is gone, as on any POSIX file.
  def unlink
    return if @unlinked
    path = @tmpfile.path
    begin
      File.unlink(path)
    rescue Errno::ENOENT
      # Removed or renamed by the program already.
    end
    Lock__.lock
    @@pending.delete(path)
    Lock__.unlock
    @unlinked = true
  end
  alias delete unlink

  def close(unlink_now = false)
    _close
    unlink_now ? unlink : nil
  end

  def close!
    close(true)
  end

  # The close itself, without the unlink: protected, as CRuby's is.
  protected def _close
    @tmpfile.close
  end

  # Reopen the closed file for reading and writing, from the start, and
  # answer it. Its content is kept: CRuby drops the create and exclusive
  # flags here, and keeps the rest of the mode: flags (an APPEND file
  # still appends), encoding: and binmode.
  def open
    @tmpfile.close unless @tmpfile.closed?
    path = @tmpfile.path
    @tmpfile = @encoding ? File.open(path, @mode, encoding: @encoding) : File.open(path, @mode)
    @tmpfile.binmode if @binmode
    @tmpfile
  end

  # The size, flushed first; a closed Tempfile asks the file on disk.
  def size
    return File.size(@tmpfile.path) if @tmpfile.closed?
    @tmpfile.flush
    @tmpfile.size
  end
  alias length size

  def inspect
    @tmpfile.closed? ? "#<#{self.class}:#{path} (closed)>" : "#<#{self.class}:#{path}>"
  end
  alias to_s inspect

  # The File the Tempfile holds: what IO#reopen and IO.select take from it.
  def to_io = @tmpfile
  def to_path = @tmpfile.to_path
  def closed? = @tmpfile.closed?

  # CRuby's Tempfile inherits from DelegateClass(File), whose Delegator
  # forwards ==, !=, eql? and hash to the wrapped File: tf == tf.open and
  # tf == tf.to_io return true, and tf.to_io == tf returns false.
  def ==(other)
    return true if other.equal?(self)
    @tmpfile == other
  end

  def !=(other)
    return false if other.equal?(self)
    @tmpfile != other
  end

  def eql?(other)
    return true if other.equal?(self)
    other.eql?(@tmpfile)
  end

  def hash = @tmpfile.hash

  # The IO surface, each method forwarded to the File with the arguments
  # it was given, answering what the File answers.
  def read(*args) = @tmpfile.read(*args)
  def readpartial(maxlen, outbuf = nil)
    outbuf.nil? ? @tmpfile.readpartial(maxlen) : @tmpfile.readpartial(maxlen, outbuf)
  end
  def gets(*args, **opts) = @tmpfile.gets(*args, **opts)
  def readline(*args, **opts) = @tmpfile.readline(*args, **opts)
  def readlines(*args, **opts) = @tmpfile.readlines(*args, **opts)
  # A literal block, not &block, and readlines, not a blockless each_line:
  # File#each_line is lowered only with a literal block.
  def each_line(*args, **opts)
    return @tmpfile.readlines(*args, **opts).each unless block_given?

    @tmpfile.each_line(*args, **opts) { |line| yield line }
  end
  def each(*args, **opts, &block) = each_line(*args, **opts, &block)
  def each_char(&block) = @tmpfile.each_char(&block)
  def each_byte(&block) = @tmpfile.each_byte(&block)
  def getc = @tmpfile.getc
  def getbyte = @tmpfile.getbyte
  def readchar = @tmpfile.readchar
  def readbyte = @tmpfile.readbyte
  def ungetc(char) = @tmpfile.ungetc(char)
  def write(*objects) = @tmpfile.write(*objects)
  def print(*objects) = @tmpfile.print(*objects)
  def puts(*objects) = @tmpfile.puts(*objects)
  def printf(format, *args) = @tmpfile.printf(format, *args)
  def putc(object) = @tmpfile.putc(object)
  def <<(object) = @tmpfile << object
  def rewind = @tmpfile.rewind
  def seek(offset, whence = IO::SEEK_SET) = @tmpfile.seek(offset, whence)
  def pos = @tmpfile.pos
  def tell = @tmpfile.tell
  def pos=(offset)
    @tmpfile.pos = offset
  end
  def eof? = @tmpfile.eof?
  def eof = @tmpfile.eof
  def lineno = @tmpfile.lineno
  def lineno=(number)
    @tmpfile.lineno = number
  end
  def flush = @tmpfile.flush
  def fsync = @tmpfile.fsync
  def sync = @tmpfile.sync
  def sync=(mode)
    @tmpfile.sync = mode
  end
  def fileno = @tmpfile.fileno
  def binmode = @tmpfile.binmode
  def binmode? = @tmpfile.binmode?
  def external_encoding = @tmpfile.external_encoding
  def truncate(length) = @tmpfile.truncate(length)
  def stat = @tmpfile.stat
  def chmod(mode) = @tmpfile.chmod(mode)
  def mtime = @tmpfile.mtime
  def lstat = @tmpfile.lstat
  def atime = @tmpfile.atime
  def ctime = @tmpfile.ctime
  def birthtime = @tmpfile.birthtime
  def chown(owner, group) = @tmpfile.chown(owner, group)
  def flock(operation) = @tmpfile.flock(operation)
  def ungetbyte(byte) = @tmpfile.ungetbyte(byte)
  def sysread(maxlen, outbuf = nil)
    outbuf.nil? ? @tmpfile.sysread(maxlen) : @tmpfile.sysread(maxlen, outbuf)
  end
  def syswrite(object) = @tmpfile.syswrite(object)
  def sysseek(offset, whence = IO::SEEK_SET) = @tmpfile.sysseek(offset, whence)
  def read_nonblock(maxlen) = @tmpfile.read_nonblock(maxlen)
  def write_nonblock(object) = @tmpfile.write_nonblock(object)
  def pread(maxlen, offset, outbuf = nil)
    outbuf.nil? ? @tmpfile.pread(maxlen, offset) : @tmpfile.pread(maxlen, offset, outbuf)
  end
  def pwrite(object, offset) = @tmpfile.pwrite(object, offset)
  def each_codepoint(&block) = @tmpfile.each_codepoint(&block)
  def fdatasync = @tmpfile.fdatasync
  def tty? = @tmpfile.tty?
  def isatty = @tmpfile.isatty
  def to_i = @tmpfile.to_i
  def pid = @tmpfile.pid
  # no transcoding on read here, so the default's nil
  def internal_encoding = nil
  # (IO#set_encoding refuses the options, `invalid:` and `undef:`)
  def set_encoding(external, internal = nil, **opts)
    raise NotImplementedError, "Tempfile#set_encoding with options" unless opts.empty?

    internal.nil? ? @tmpfile.set_encoding(external) : @tmpfile.set_encoding(external, internal)
  end
  def close_read = @tmpfile.close_read
  def close_write = @tmpfile.close_write
  def advise(advice, offset = 0, len = 0) = @tmpfile.advise(advice, offset, len)
  def autoclose? = @tmpfile.autoclose?
  def autoclose=(bool)
    @tmpfile.autoclose = bool
  end
  def close_on_exec? = @tmpfile.close_on_exec?
  def close_on_exec=(bool)
    @tmpfile.close_on_exec = bool
  end
  def fcntl(command, argument = 0) = @tmpfile.fcntl(command, argument)
  def timeout = @tmpfile.timeout
  def timeout=(seconds)
    @tmpfile.timeout = seconds
  end
end

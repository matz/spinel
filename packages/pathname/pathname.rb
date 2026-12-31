# Spinel bundled `pathname`.
#
# A Pathname is a String path with methods on it, so a path stops being an
# untyped string that any other string can be mistaken for. It carries no
# state beyond that string: two Pathnames with equal strings are equal, hash
# alike, and sort by string order.
#
# The split is the same as CRuby's. The pure-path half (#+, #parent,
# #cleanpath, #relative_path_from, #descend) is string manipulation and never
# touches the disk, so it answers for paths that do not exist. The rest
# delegates to File and Dir with the receiver as the path argument.
#
# Not modelled: Pathname.mktmpdir. Kernel#Pathname() is the
# toplevel method at the end of this file, spelled the way BigDecimal() and
# URI() are.

require "find"

class Pathname
  VERSION = +"0.4.0" # not frozen, as in CRuby

  SEPARATOR = "/"
  SEPARATOR_PAT = /\//

  def initialize(path)
    # File.path checks #to_path, then #to_str.
    # Keep a copy so changing the caller's String cannot change the path.
    @path = File.path(path).dup
    raise ArgumentError, "path name contains null byte" if @path.include?("\0")
  rescue TypeError => e
    raise e.class, "Pathname.new requires a String, #to_path or #to_str", cause: nil
  end

  # The working directory, as a Pathname.
  def self.pwd
    new(Dir.pwd)
  end

  def self.getwd
    new(Dir.pwd)
  end

  # Every path matching the glob pattern (or any of a list of them), as
  # Pathnames, under `base:` when it is given; with a block, yields them and
  # answers nil. A Float flags value is truncated, as CRuby truncates it; a
  # flags value that is neither an Integer nor a Float raises TypeError (a
  # Rational or an object with #to_int is not accepted). Dir.glob owns the
  # flags' matching semantics.
  def self.glob(pattern, flags = 0, base: nil, sort: true)
    paths = glob_strings(pattern, flags, base, sort).map { |x| new(x) }
    return paths unless block_given?
    paths.each { |x| yield x }
    nil
  end

  def self.glob_strings(pattern, flags, base, sort)
    flags = flags.to_i if flags.is_a?(Float)
    unless flags.is_a?(Integer)
      raise TypeError, "no implicit conversion from nil to integer" if flags.nil?
      what = flags == true || flags == false ? flags.to_s : flags.class.to_s
      raise TypeError, "no implicit conversion of #{what} into Integer"
    end
    dir = base ? File.path(base) : ""
    out = []
    [pattern].flatten.each do |pat|
      Dir.glob(File.path(pat), flags, base: dir, sort: sort).each { |x| out.push(x) }
    end
    out
  end

  # ---- conversion and identity ----

  # A copy, so that changing the answer cannot change the path.
  def to_s
    @path.dup
  end

  # The name File and Dir want. Defining it is what lets a Pathname be handed
  # to an API expecting a path without an explicit #to_s at every call.
  def to_path
    @path.dup
  end

  def inspect
    "#<Pathname:#{@path}>"
  end

  def ==(other)
    other.is_a?(Pathname) && "#{other}" == @path
  end

  def eql?(other)
    self == other
  end

  alias === ==

  # the path with String#sub applied, as a Pathname: a replacement or a
  # block, as String#sub takes (neither is its ArgumentError)
  def sub(pattern, *rest)
    if rest.size == 1
      Pathname.new(@path.sub(pattern, rest[0]))
    elsif rest.empty? && block_given?
      Pathname.new(@path.sub(pattern) { |m| yield m })
    else
      raise ArgumentError, "wrong number of arguments (given #{rest.size + 1}, expected 2)"
    end
  end

  def hash
    @path.hash
  end

  # String order over the paths, with the separator before every other
  # character, so a directory's entries come right after it (a, a/b, a.b).
  # nil for anything that is not a Pathname. CRuby's Pathname is not
  # Comparable: there is no `<`.
  def <=>(other)
    return nil unless other.is_a?(Pathname)
    @path.tr(SEPARATOR, "\0") <=> "#{other}".tr(SEPARATOR, "\0")
  end

  def freeze
    @path.freeze
    super
  end

  # ---- pure path manipulation (no disk access) ----

  # self + other, as CRuby's Pathname#plus joins them. An absolute `other`
  # replaces the receiver. Otherwise other's leading "." components drop and
  # each leading ".." takes the receiver's last name off
  # (`Pathname.new("a/b") + ".."` is `a`), and the rest of other is joined as
  # written: `a + "b/./c"` is `a/b/./c`, not cleaned.
  def +(other)
    # Every branch answers a Pathname. A method that returns its argument on
    # one path and a fresh object on another has no single type here, and the
    # boxed result made the NEXT `/` in a chain compile as numeric division.
    Pathname.new(Pathname.plus_str(@path, Pathname.path_str(other)))
  end

  def /(other)
    self + other
  end

  def join(*parts)
    parts.reduce(self) { |acc, part| acc + part }
  end

  def parent
    self + ".."
  end

  def dirname
    Pathname.new(File.dirname(@path))
  end

  def basename(*suffix)
    return Pathname.new(File.basename(@path)) if suffix.empty?
    if suffix.size > 1
      raise ArgumentError, "wrong number of arguments (given #{suffix.size + 1}, expected 1..2)"
    end
    Pathname.new(File.basename(@path, "" + suffix[0]))
  end

  def extname
    File.extname(@path)
  end

  # Replace the extension (or append one when there is none).
  def sub_ext(ext)
    old = File.extname(@path)
    stem = old == "" ? @path : @path[0, @path.rindex(old)]
    Pathname.new(stem + ext)
  end

  def absolute?
    @path.start_with?(SEPARATOR)
  end

  def relative?
    !absolute?
  end

  def root?
    s = @path
    return false if s == ""

    s.each_char { |ch| return false if ch != SEPARATOR }
    true
  end

  # Remove `.` components, resolve `..` against the preceding component, and
  # collapse repeated separators. Purely lexical: a `..` after a symlink is
  # NOT what the filesystem would resolve, which is what #realpath is for.
  # With `consider_symlink` true, a `..` after a name and a trailing `/` or
  # `/.` stay, as a symlink could give them a meaning.
  def cleanpath(consider_symlink = false)
    Pathname.new(consider_symlink ? Pathname.clean_str_keeping_dotdot(@path) : Pathname.clean_str(@path))
  end

  def expand_path(base = nil)
    Pathname.new(base ? File.expand_path(@path, "#{base}") : File.expand_path(@path))
  end

  # [dirname, basename]
  def split
    [dirname, basename]
  end

  # Each name component in order, without separators. With a block it yields
  # them and answers nil, as CRuby does; without one it answers an Enumerator
  # over them. So do #descend and #ascend.
  def each_filename
    return to_enum(:each_filename) unless block_given?
    names = []
    rest = @path
    while (r = Pathname.chop_basename(rest))
      rest = r[0]
      names.unshift(r[1])
    end
    names.each { |x| yield x }
    nil
  end

  # Root first, receiver last.
  def descend
    return to_enum(:descend) unless block_given?
    descend_paths.each { |x| yield x }
    nil
  end

  # Receiver first, root last.
  def ascend
    return to_enum(:ascend) unless block_given?
    descend_paths.reverse.each { |x| yield x }
    nil
  end

  # The Pathnames #descend walks, root first: the path as written, then with
  # its last name taken off, down to its first name or the root.
  def descend_paths
    out = [Pathname.new(@path)]
    rest = @path
    while (r = Pathname.chop_basename(rest))
      rest = r[0]
      break if rest == ""
      last = Pathname.chop_basename(rest)
      out.unshift(Pathname.new(last ? last[0] + last[1] : SEPARATOR))
    end
    out
  end
  private :descend_paths

  # The path that reaches self when resolved against base. Lexical, so it can
  # answer for paths that do not exist; raises when the two share no anchor
  # (one absolute, one relative).
  def relative_path_from(base)
    b = Pathname.path_str(base)
    if absolute? != b.start_with?(SEPARATOR)
      raise ArgumentError, "different prefix: #{(absolute? ? SEPARATOR : '').inspect} and #{Pathname.clean_str(b).inspect}"
    end

    mine = Pathname.split_str(Pathname.clean_str(@path))
    cleaned_base = Pathname.clean_str(b)
    theirs = Pathname.split_str(cleaned_base)
    i = 0
    i += 1 while i < mine.length && i < theirs.length && mine[i] == theirs[i]
    j = i
    while j < theirs.length
      raise ArgumentError, "base_directory has ..: #{cleaned_base.inspect}" if theirs[j] == ".."
      j += 1
    end
    out = []
    (theirs.length - i).times { out.push("..") }
    j = i
    while j < mine.length
      out.push(mine[j])
      j += 1
    end
    Pathname.new(out.empty? ? "." : out.join(SEPARATOR))
  end

  # ---- predicates and stat (disk access) ----

  def exist?
    File.exist?(@path)
  end

  def file?
    File.file?(@path)
  end

  def directory?
    File.directory?(@path)
  end

  def symlink?
    File.symlink?(@path)
  end

  def readable?
    File.readable?(@path)
  end

  def writable?
    File.writable?(@path)
  end

  def executable?
    File.executable?(@path)
  end

  def size
    File.size(@path)
  end

  def zero?
    File.zero?(@path)
  end

  def ftype
    File.ftype(@path)
  end

  def mtime
    File.mtime(@path)
  end

  def atime
    File.atime(@path)
  end

  def ctime
    File.ctime(@path)
  end

  def stat
    File.stat(@path)
  end

  def lstat
    File.lstat(@path)
  end

  # A relative receiver is taken from `base` when it is given.
  def realpath(base = nil)
    Pathname.new(File.realpath(__spinel_from(base)))
  end

  def realdirpath(base = nil)
    Pathname.new(File.realdirpath(__spinel_from(base)))
  end

  def __spinel_from(base)
    base.nil? || absolute? ? @path : File.join(File.path(base), @path)
  end
  private :__spinel_from

  # the rest of FileTest, as File answers it for the path
  def blockdev?
    File.blockdev?(@path)
  end

  def chardev?
    File.chardev?(@path)
  end

  def executable_real?
    File.executable_real?(@path)
  end

  def grpowned?
    File.grpowned?(@path)
  end

  def owned?
    File.owned?(@path)
  end

  def pipe?
    File.pipe?(@path)
  end

  def readable_real?
    File.readable_real?(@path)
  end

  def setgid?
    File.setgid?(@path)
  end

  def setuid?
    File.setuid?(@path)
  end

  def size?
    File.size?(@path)
  end

  def socket?
    File.socket?(@path)
  end

  def sticky?
    File.sticky?(@path)
  end

  def world_readable?
    File.world_readable?(@path)
  end

  def world_writable?
    File.world_writable?(@path)
  end

  def writable_real?
    File.writable_real?(@path)
  end

  def birthtime
    File.birthtime(@path)
  end

  def readlink
    Pathname.new(File.readlink(@path))
  end

  # A mount point: on another device than its parent, or its own parent ("/")
  def mountpoint?
    st = lstat
    up = parent.lstat
    st.dev != up.dev || st.ino == up.ino
  rescue Errno::ENOENT
    false
  end

  # ---- changing the file ----

  def chmod(mode)
    File.chmod(mode, @path)
  end

  def lchmod(mode)
    File.lchmod(mode, @path)
  end

  # a nil id leaves it as it is: -1 to chown(2), as File.chown's own nil
  def chown(owner, group)
    File.chown(owner.nil? ? -1 : owner, group.nil? ? -1 : group, @path)
  end

  def lchown(owner, group)
    File.lchown(owner.nil? ? -1 : owner, group.nil? ? -1 : group, @path)
  end

  # nil is the current time
  def utime(atime, mtime)
    File.utime(atime || Time.now, mtime || Time.now, @path)
  end

  def lutime(atime, mtime)
    File.lutime(atime || Time.now, mtime || Time.now, @path)
  end

  def truncate(length)
    File.truncate(@path, length)
  end

  # this path as a hard link / a symbolic link to old
  def make_link(old)
    File.link(old, @path)
  end

  def make_symlink(old)
    File.symlink(old, @path)
  end

  def fnmatch(pattern, flags = 0)
    File.fnmatch("" + pattern, @path, flags)
  end
  alias fnmatch? fnmatch

  # ---- reading and writing ----

  # read, binread, readlines, write and binwrite take what File's take after
  # the path: a length and offset (a separator and limit, chomp: for
  # readlines), and the open options (mode:, encoding:, binmode:, perm: ...),
  # as CRuby's do. A String is UTF-8 or binary here: an encoding other than
  # those raises NotImplementedError, an unknown one is ignored, as CRuby
  # ignores it.
  def read(length = nil, offset = nil, **opts)
    kind = __spinel_read_kind(opts)
    # (a byte order mark is looked for in a read of the whole file only: a
    # read with a length answers its bytes as they are)
    kind = :default if kind == :bom && !length.nil?
    s = File.read(@path, length, offset)
    __spinel_read_as(s, kind, length.nil? && (offset.nil? || offset == 0))
  end

  def binread(length = nil, offset = nil)
    File.binread(@path, length, offset)
  end

  def readlines(*args, chomp: false, **opts)
    kind = __spinel_read_kind(opts)
    lines = case args.size
            when 0 then File.readlines(@path, chomp: chomp)
            when 1 then File.readlines(@path, args[0], chomp: chomp)
            when 2 then File.readlines(@path, args[0], args[1], chomp: chomp)
            else raise ArgumentError, "wrong number of arguments (given #{args.size + 1}, expected 1..3)"
            end
    lines.each_with_index.map { |line, i| __spinel_read_as(line, kind, i == 0) }
  end

  def write(content, offset = nil, **opts)
    __spinel_write(content, offset, opts, false)
  end

  def binwrite(content, offset = nil, **opts)
    __spinel_write(content, offset, opts, true)
  end

  # With a block, answers nil (CRuby's Pathname#each_line is IO.foreach's);
  # without one, an Enumerator over the lines. The encoding options follow readlines.
  def each_line(*args, chomp: false, **opts)
    unless block_given?
      return to_enum(:each_line, *args, chomp: chomp) if opts.empty?
      return Enumerator.new { |y| each_line(*args, chomp: chomp, **opts) { |line| y << line } }
    end
    if args.empty? && opts.empty?
      File.foreach(@path, chomp: chomp) { |line| yield line }
      return nil
    end
    kind = __spinel_read_kind(opts)
    first = true
    emit = proc do |line|
      yield __spinel_read_as(line, kind, first)
      first = false
    end
    case args.size
    when 0 then File.foreach(@path, chomp: chomp) { |line| emit.call(line) }
    when 1 then File.foreach(@path, args[0], chomp: chomp) { |line| emit.call(line) }
    when 2 then File.foreach(@path, args[0], args[1], chomp: chomp) { |line| emit.call(line) }
    else raise ArgumentError, "wrong number of arguments (given #{args.size + 1}, expected 1..3)"
    end
    nil
  end

  # The open File, or with a block the block's value, the File closed after it.
  # Takes the mode and the permissions as arguments or as mode: and perm:.
  def open(omode = nil, operm = nil, **opts)
    raise ArgumentError, "mode specified twice" if !omode.nil? && opts[:mode]
    raise ArgumentError, "perm specified twice" if !operm.nil? && opts[:perm]
    m = omode || opts[:mode] || "r"
    pm = operm || opts[:perm] || 0o666
    enc = opts[:encoding] || opts[:external_encoding]
    io = enc ? File.open(@path, m, pm, encoding: enc) : File.open(@path, m, pm)
    io.binmode if opts[:binmode]
    return io unless block_given?
    begin
      yield io
    ensure
      io.close unless io.closed?
    end
  end

  # The number of a new file descriptor, which the caller closes.
  def sysopen(mode = "r", perm = 0o666)
    mode = "r" if mode.nil?
    perm = 0o666 if perm.nil?
    if mode.is_a?(Integer)
      flags = mode
    elsif !mode.is_a?(String) && mode.respond_to?(:to_int) && (iv = mode.to_int).is_a?(Integer)
      flags = iv
    else
      if mode.is_a?(String)
        s = mode
      elsif mode.respond_to?(:to_str)
        s = mode.to_str
        raise TypeError, "can't convert #{mode.class} to String (#{mode.class}#to_str gives #{s.class})" unless s.is_a?(String)
      else
        name = mode.equal?(true) ? "true" : mode.equal?(false) ? "false" : mode.class.to_s
        raise TypeError, "no implicit conversion of #{name} into String"
      end
      raise ArgumentError, "string contains null byte" if s.include?("\0")
      m = s.split(":", 2)[0] || ""
      plus = false
      bin = false
      text = false
      excl = false
      i = 1
      while i < m.length
        ch = m[i]
        if ch == "+"
          plus = true
        elsif ch == "b"
          bin = true
        elsif ch == "t"
          text = true
        elsif ch == "x"
          excl = true
        else
          raise ArgumentError, "invalid access mode #{s}"
        end
        i += 1
      end
      raise ArgumentError, "invalid access mode #{s}" if bin && text
      flags = case m[0]
              when "r"
                raise ArgumentError, "invalid access mode #{s}" if excl
                plus ? File::RDWR : File::RDONLY
              when "w"
                (plus ? File::RDWR : File::WRONLY) | File::CREAT | File::TRUNC | (excl ? File::EXCL : 0)
              when "a"
                raise ArgumentError, "invalid access mode #{s}" if excl
                (plus ? File::RDWR : File::WRONLY) | File::CREAT | File::APPEND
              else
                raise ArgumentError, "invalid access mode #{s}"
              end
    end
    IO.sysopen(@path, flags, perm)
  end

  private

  # The read options as one of :text, :binary, :bom (UTF-8 with a leading
  # byte order mark dropped) or :default (text, or bytes for a read with a
  # length, as File.read answers); an open mode that cannot read raises
  # IOError, as CRuby's open does.
  def __spinel_read_kind(opts)
    mode = opts[:mode]
    enc = opts[:encoding] || opts[:external_encoding]
    bin = false
    if mode.is_a?(Integer)
      __spinel_unreadable(mode) if (mode & 3) == File::WRONLY
    elsif !mode.nil?
      m, menc = mode.to_s.split(":", 2)
      __spinel_unreadable(m) unless m.start_with?("r") || m.include?("+")
      bin = m.include?("b")
      enc ||= menc
      if opts.key?(:binmode) && m.include?("b")
        raise ArgumentError, "binmode specified twice"
      end
    end
    if opts[:binmode] && opts[:textmode]
      raise ArgumentError, "both textmode and binmode specified"
    end
    bin ||= opts[:binmode] ? true : false
    if enc
      name = enc.to_s.split(":", 2)[0].upcase
      return :bom if name == "BOM|UTF-8"
      return :text if name == "UTF-8"
      return :binary if name == "BINARY" || name == "ASCII-8BIT"
      if Encoding.name_list.any? { |n| n.upcase == name }
        raise NotImplementedError, "spinel: a String is UTF-8 or binary, not #{enc}"
      end
    end
    bin ? :binary : :default
  end

  # (the open runs first, as CRuby's does: "w" truncates the file, then the
  # read raises)
  def __spinel_unreadable(mode)
    File.open(@path, mode) { |_io| nil }
    raise IOError, "not opened for reading"
  end

  def __spinel_read_as(s, kind, at_start)
    case kind
    when :binary then s.b
    when :text then s.dup.force_encoding("UTF-8")
    when :bom
      if at_start && s.b.start_with?("\xEF\xBB\xBF".b)
        s.b[3..].force_encoding("UTF-8")
      else
        s.dup.force_encoding("UTF-8")
      end
    else s
    end
  end

  def __spinel_write(content, offset, opts, bin)
    mode = opts[:mode]
    perm = opts[:perm]
    enc = opts[:encoding] || opts[:external_encoding]
    if enc
      name = enc.to_s.split(":", 2)[0].upcase
      unless name == "UTF-8" || name == "BINARY" || name == "ASCII-8BIT" || !Encoding.name_list.any? { |n| n.upcase == name }
        raise NotImplementedError, "spinel: a String is UTF-8 or binary, not #{enc}"
      end
    end
    if offset.nil?
      mode ||= bin ? "wb" : "w"
      return File.write(@path, content, mode: mode, perm: perm) if perm
      return File.write(@path, content, mode: mode)
    end
    return File.write(@path, content, offset) if mode.nil? && perm.nil?
    File.open(@path, mode || "r+", perm || 0o666) do |io|
      io.seek(offset)
      io.write(content)
    end
  end

  public

  # ---- directory contents ----

  # Names only, including "." and "..", as Pathnames -- matching CRuby.
  def entries
    Dir.entries(@path).map { |x| Pathname.new(x) }
  end

  # each entry's name, "." and ".." included, as a Pathname
  def each_entry
    return to_enum(:each_entry) unless block_given?
    Dir.foreach(@path) { |x| yield Pathname.new(x) }
    nil
  end

  # with a block, the block's value (the Dir is closed after it); without
  # one, the open Dir, as CRuby's (which hands its block on to Dir.open)
  def opendir
    return Dir.open(@path) unless block_given?
    Dir.open(@path) { |dir| yield dir }
  end

  # The children without "." and "..": full paths by default, bare names
  # with `with_directory` false (CRuby's argument of the same name).
  def children(with_directory = true)
    names = Dir.children(@path).sort
    with_directory ? names.map { |x| self + x } : names.map { |x| Pathname.new(x) }
  end

  # With a block, answers the children; without one, an Enumerator over them.
  def each_child(with_directory = true)
    return to_enum(:each_child, with_directory) unless block_given?
    out = children(with_directory)
    out.each { |x| yield x }
    out
  end

  def empty?
    directory? ? Dir.empty?(@path) : File.zero?(@path)
  end

  # Glob rooted at this directory: each match under it, joined on with `+`,
  # whose folding matters here for a receiver of "." (which vanishes) and a
  # match of "." (which is the receiver).
  def glob(pattern, flags = 0, sort: true)
    paths = Pathname.glob_strings(pattern, flags, @path, sort).map { |x| self + x }
    return paths unless block_given?
    paths.each { |x| yield x }
    nil
  end

  # Every path under this one, receiver first, depth first, by Find.find: a
  # missing receiver is ENOENT, Find.prune skips a directory, and a symlinked
  # directory is yielded but not descended into. Under "." the paths come
  # without the "./".
  def find(ignore_error: true)
    return to_enum(:find, ignore_error: ignore_error) unless block_given?
    if @path == "."
      Find.find(@path, ignore_error: ignore_error) { |f| yield Pathname.new(f.delete_prefix("./")) }
    else
      Find.find(@path, ignore_error: ignore_error) { |f| yield Pathname.new(f) }
    end
    nil
  end

  # ---- mutation ----

  def mkdir(mode = 0o777)
    Dir.mkdir(@path, mode)
  end

  def rmdir
    Dir.rmdir(@path)
  end

  # mkdir -p: every missing ancestor, then self. A path that already exists as
  # a directory is not an error.
  # `mode:` is the mode of each directory made.
  def mkpath(mode: nil)
    # an empty path names no directory: Dir.mkdir raises what CRuby raises
    Dir.mkdir(@path) if @path.empty?
    descend.each do |dir|
      next if dir.directory?
      Dir.mkdir(dir.to_s)
      File.chmod(mode, dir.to_s) if mode
    end
    self
  end

  # rm -rf, as CRuby's FileUtils.rm_rf: files and symlinks are unlinked,
  # directories are emptied first, and a path that is not there or an entry
  # that cannot be removed is skipped -- the answer is self either way. Like
  # find, this walks against an explicit stack rather than recursing, so a
  # deep tree costs one rescue frame at a time, not one per level; the
  # entries are listed parent-first and removed in reverse, which puts every
  # child before its directory.
  # `noop:` and `verbose:` are rm_rf's: verbose: prints the command first.
  def rmtree(noop: nil, verbose: nil, secure: nil)
    puts "rm -rf #{@path}" if verbose
    return self if noop
    stack = [self]
    order = []
    until stack.empty?
      cur = stack.pop
      order.push(cur)
      next unless cur.directory? && !cur.symlink?

      begin
        cur.children.each { |k| stack.push(k) }
      rescue SystemCallError
        # a directory that cannot be listed is left as it is, like rm -rf
      end
    end
    i = order.length - 1
    while i >= 0
      order[i].rmtree_entry
      i -= 1
    end
    self
  end

  # One entry of rmtree: a directory is emptied by then, so rmdir; anything
  # else, a symlink to a directory included, is unlinked. A failure is
  # skipped, as rm -rf skips it; the answer is not used. Protected, so the
  # public surface stays CRuby's.
  protected def rmtree_entry
    if directory? && !symlink?
      Dir.rmdir(@path)
    else
      File.delete(@path)
    end
  rescue SystemCallError
    nil
  end

  # CRuby's order: the directory unlink first, the file unlink on ENOTDIR, so
  # a missing path reports dir_s_rmdir there and here alike.
  def delete
    Dir.unlink(@path)
  rescue Errno::ENOTDIR
    File.unlink(@path)
  end

  def unlink
    delete
  end

  def rename(to)
    File.rename(@path, File.path(to))
  end

  # ---- string helpers, shared by the pure-path methods ----

  # The name components of a path, with separators, "" and "." removed.
  # CRuby's Pathname#plus on the two strings (pathname.rb): path2's names are
  # listed with where each starts; its leading "." names drop, and each
  # leading ".." cancels a name of path1 that is not "." or ".." itself. What
  # is left of path2 is joined, from where its first remaining name starts.
  def self.plus_str(path1, path2)
    prefix2 = path2
    starts2 = []
    names2 = []
    while (r2 = chop_basename(prefix2))
      prefix2 = r2[0]
      starts2.unshift(prefix2.length)
      names2.unshift(r2[1])
    end
    return path2 if prefix2 != ""

    prefix1 = path1
    while true
      while !names2.empty? && names2.first == "."
        starts2.shift
        names2.shift
      end
      r1 = chop_basename(prefix1)
      break unless r1
      prefix1 = r1[0]
      name1 = r1[1]
      next if name1 == "."
      if name1 == ".." || names2.empty? || names2.first != ".."
        prefix1 = prefix1 + name1
        break
      end
      starts2.shift
      names2.shift
    end
    has_name1 = !chop_basename(prefix1).nil?
    # at the root, a ".." has nothing to cancel and drops
    at_root = !has_name1 && File.basename(prefix1).include?(SEPARATOR)
    if at_root
      while !names2.empty? && names2.first == ".."
        starts2.shift
        names2.shift
      end
    end
    if !names2.empty?
      suffix2 = path2[starts2.first..-1]
      has_name1 || at_root ? File.join(prefix1, suffix2) : prefix1 + suffix2
    else
      has_name1 || at_root ? prefix1 : File.dirname(prefix1)
    end
  end

  # The path an operand names, by Pathname.new's rules: a String, a Pathname,
  # or an object with #to_path or #to_str. nil and 1 name none (TypeError).
  def self.path_str(other)
    new(other).to_s
  end

  # [the path before its last name, the last name], or nil for "" and the root
  def self.chop_basename(path)
    base = File.basename(path)
    return nil if base == "" || base == SEPARATOR
    [path[0, path.rindex(base)], base]
  end

  # cleanpath(true) on a raw string: only repeated separators, "." names, and
  # ".." at the root go.
  def self.clean_str_keeping_dotdot(path)
    abs = path.start_with?(SEPARATOR)
    names = split_str(path)
    names.shift while abs && names.first == ".."
    return abs ? SEPARATOR : "." if names.empty?

    if names.last != ".."
      if File.basename(path) == "."
        names.push(".")
      elsif path.end_with?(SEPARATOR)
        names.push("")
      end
    end
    "#{abs ? SEPARATOR : ''}#{names.join(SEPARATOR)}"
  end

  def self.split_str(path)
    out = []
    path.split(SEPARATOR).each do |part|
      out.push(part) unless part == "" || part == "."
    end
    out
  end

  # cleanpath on a raw string: resolve "." and ".." lexically and collapse
  # repeated separators. A leading ".." survives in a relative path (there is
  # no anchor above it to cancel against) but is dropped at an absolute root,
  # where "/.." is "/".
  def self.clean_str(path)
    abs = path.start_with?(SEPARATOR)
    out = []
    split_str(path).each do |part|
      if part == ".."
        if out.empty?
          out.push(part) unless abs
        elsif out[-1] == ".."
          out.push(part)
        else
          out.pop
        end
      else
        out.push(part)
      end
    end
    body = out.join(SEPARATOR)
    return "#{SEPARATOR}#{body}" if abs

    body == "" ? "." : body
  end
end

# Kernel#Pathname(path): the conversion function CRuby mixes into Kernel.
# A Pathname comes back as itself; anything else goes through Pathname.new.
def Pathname(path)
  return path if path.is_a?(Pathname)
  Pathname.new(path)
end

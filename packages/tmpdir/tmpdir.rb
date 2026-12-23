# Spinel bundled `tmpdir` -- a carried-C spin package (Path B).
#
# Dir.tmpdir and Dir.mktmpdir live in this package's C (sp_tmpdir.c,
# linked only when `require "tmpdir"` appears). The block form,
# prefix_suffix handling, and UNUSABLE_CHARS filtering are plain Ruby.
#
# CRuby's tmpdir.rb requires fileutils at load time, so a program that only
# requires tmpdir (or tempfile, which requires tmpdir) can name FileUtils.
# This package does the same, and its block form cleans up through
# FileUtils.remove_entry as CRuby's does.
require "fileutils"

module TmpdirPackage
  native_lib "tmpdir"
  native_obj "packages/tmpdir/sp_tmpdir.o"
  native_func :Dir_tmpdir_expand, [:string], :string, "sp_Dir_tmpdir_expand"
  native_func :Dir_tmpdir_check,  [:string], :int,    "sp_Dir_tmpdir_check"
  native_func :Dir_systmpdir,     [],        :string, "sp_Dir_systmpdir"
  native_func :Dir_mktmpdir_pps, [:string, :string, :string, :int], :string, "sp_Dir_mktmpdir_pps"

  # The expanded candidate when it is usable, else nil, with tmpdir.rb's
  # warning for a directory it passes over (one it cannot stat it passes
  # over without a word).
  def self.tmpdir_try(name, dir)
    return nil if dir.nil? || dir.empty?
    dir = TmpdirPackage.Dir_tmpdir_expand(dir)
    case TmpdirPackage.Dir_tmpdir_check(dir)
    when 0 then return dir
    when 2 then warn "#{name} is not a directory: #{dir}"
    when 3 then warn "#{name} is not writable: #{dir}"
    when 4 then warn "#{name} is world-writable: #{dir}"
    end
    nil
  end
end

# Characters CRuby strips from prefix/suffix to keep paths portable.
UNUSABLE_CHARS = "^,-.0-9A-Z_a-z~"

class Dir
  # CRuby's Dir::Tmpname, which makes a name and hands it to the block to
  # create; an Errno::EEXIST out of the block asks for another name.
  module Tmpname
    UNUSABLE_CHARS = "^,-.0-9A-Z_a-z~"

    def self.tmpdir
      Dir.tmpdir
    end

    def self.create(basename, tmpdir = nil, max_try: nil, **options)
      if tmpdir
        origdir = tmpdir = File.path(tmpdir)
        raise ArgumentError, "empty parent path" if tmpdir.empty?
      else
        tmpdir = Dir.tmpdir
      end
      prefix, suffix = basename
      prefix = (String.try_convert(prefix) or raise ArgumentError, "unexpected prefix: #{prefix.inspect}")
      prefix = prefix.delete(UNUSABLE_CHARS)
      if suffix
        suffix = (String.try_convert(suffix) or raise ArgumentError, "unexpected suffix: #{suffix.inspect}")
        suffix = suffix.delete(UNUSABLE_CHARS)
      end
      # false, then an Integer: a block that takes the path alone leaves the
      # count over, and a nil-or-Integer one raises there.
      n = false
      path = nil
      begin
        date = Time.now.strftime("%Y%m%d")
        # CRuby draws below 36**6, which an Integer of a 32-bit target does
        # not hold: the six digits are drawn as two halves of three.
        high, low = Array.new(2) { (Random.urandom(4).unpack1("l") & 0x3FFFFFFF) % 36**3 }
        random = high.zero? ? low.to_s(36) : high.to_s(36) + low.to_s(36).rjust(3, "0")
        path = File.join(tmpdir, "#{prefix}#{date}-#{Process.pid}-#{random}#{n ? "-#{n}" : ""}#{suffix || ""}")
        yield(path, n || nil, options, origdir)
      rescue Errno::EEXIST
        n ||= 0
        n += 1
        retry if !max_try or n < max_try
        raise "cannot generate temporary name using '#{basename}' under '#{tmpdir}'"
      end
      path
    end
  end
end

# Plain Ruby surface on top of the C binding. Dir is a class in spinel
# (not a module), so reopen it directly and add the singleton methods.
class Dir
  # CRuby's candidates, in its order: $TMPDIR, $TMP, $TEMP, Etc.systmpdir,
  # /tmp, then the current directory. ENV is read at each call. A candidate
  # is expanded BEFORE the usability check, on the path that is actually
  # handed back: the expansion is lexical, so a `..` after a symlink names
  # a different directory than the string the shell left, and checking the
  # raw one could answer a directory nothing can be created in.
  def self.tmpdir
    r = TmpdirPackage.tmpdir_try("TMPDIR", ENV["TMPDIR"]) ||
        TmpdirPackage.tmpdir_try("TMP", ENV["TMP"]) ||
        TmpdirPackage.tmpdir_try("TEMP", ENV["TEMP"]) ||
        TmpdirPackage.tmpdir_try("system temporary path", TmpdirPackage.Dir_systmpdir) ||
        TmpdirPackage.tmpdir_try("/tmp", "/tmp") ||
        TmpdirPackage.tmpdir_try(".", ".")
    raise ArgumentError, "could not find a temporary directory" unless r
    r
  end

  def self.mktmpdir(prefix_suffix = nil, parent_dir = nil, *rest, **options, &block)
    # Normalize prefix_suffix: nil -> "d", string -> s, array -> [a, b].
    if prefix_suffix.nil?
      prefix = "d"
      suffix = nil
    elsif prefix_suffix.is_a?(Array)
      p0 = prefix_suffix[0]
      prefix = p0.is_a?(String) ? p0 : (String.try_convert(p0) or
        raise ArgumentError, "unexpected prefix: #{p0.inspect}")
      p1 = prefix_suffix[1]
      if p1
        suffix = p1.is_a?(String) ? p1 : (String.try_convert(p1) or
          raise ArgumentError, "unexpected suffix: #{p1.inspect}")
      else
        suffix = nil
      end
    else
      prefix = prefix_suffix.is_a?(String) ? prefix_suffix :
               (String.try_convert(prefix_suffix) or
                raise ArgumentError, "unexpected prefix: #{prefix_suffix.inspect}")
      suffix = nil
    end
    # CRuby: strip unusable characters from prefix and suffix.
    prefix = prefix.delete(UNUSABLE_CHARS)
    suffix = suffix.delete(UNUSABLE_CHARS) if suffix

    # parent_dir: explicit, or Dir.tmpdir. CRuby's Tmpname.create also
    # accepts a positional tmpdir arg, but the public API only documents
    # the 2-arg form.
    parent = parent_dir ? File.path(parent_dir) : Dir.tmpdir
    raise ArgumentError, "empty parent path" if parent.empty?

    # CRuby's max_try bounds the retries on a name collision. It was
    # computed and then dropped, so the option was silently ignored.
    max_try = options[:max_try] || 10000
    raise ArgumentError, "max_try must be positive" if max_try < 1

    path = TmpdirPackage.Dir_mktmpdir_pps(prefix, parent, suffix || "", max_try)

    if block
      begin
        yield path.dup
      ensure
        # CRuby raises ArgumentError if the parent directory is
        # world-writable without the sticky bit: a symlink there could
        # redirect our cleanup to an arbitrary location. Check the
        # parent first, before touching path, so we never delete
        # through a hostile parent. CRuby runs this check only when
        # no parent was given; a parent the caller named is the
        # caller's to vouch for.
        unless parent_dir
          base = File.dirname(path)
          stat = File.stat(base) rescue nil
          if stat && (stat.mode & 0o002) != 0 && (stat.mode & 0o1000) == 0
            # world-writable (o+w) and NOT sticky (no t-bit) -> reject.
            raise ArgumentError, "parent directory is world writable but not sticky: #{base}"
          end
        end
        FileUtils.remove_entry(path) if File.symlink?(path) || File.exist?(path)
      end
    else
      path
    end
  end
end

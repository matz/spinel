# Spinel bundled `tmpdir` -- a carried-C spin package (Path B).
#
# What Dir.tmpdir asks about a candidate lives in this package's C
# (sp_tmpdir.c, linked only when `require "tmpdir"` appears). The rest is
# plain Ruby.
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

  # CRuby's: Tmpname.create makes the name, mkdir the directory, so the errors
  # and the options are theirs.
  def self.mktmpdir(prefix_suffix = nil, *rest, **options, &block)
    base = nil
    path = Tmpname.create(prefix_suffix || "d", *rest, **options) do |tmpname, _n, _opts, origdir|
      base = origdir
      Dir.mkdir(tmpname, 0700)
    end
    return path unless block

    begin
      yield path.dup
    ensure
      # A parent that is world-writable without the sticky bit could have a
      # symlink put there that redirects the cleanup: refused before touching
      # path. A parent the caller named is the caller's to vouch for.
      unless base
        base = File.dirname(path)
        stat = File.stat(base)
        if (stat.mode & 0o002) != 0 && (stat.mode & 0o1000) == 0
          raise ArgumentError, "parent directory is world writable but not sticky: #{base}"
        end
      end
      FileUtils.remove_entry path
    end
  end
end

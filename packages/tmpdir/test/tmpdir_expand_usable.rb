# The usability check runs on the EXPANDED path, the one Dir.tmpdir hands
# back, not on $TMPDIR as the shell left it. The expansion is lexical, so a
# `..` after a symlink names a different directory than the raw string: here
# "<base>/ro/ln/.." resolves through the link to a writable directory while
# the expanded "<base>/ro" is not writable at all. Checking the raw path
# answered "<base>/ro", and Dir.mktmpdir then raised where CRuby falls back
# to the next candidate. Both warn "TMPDIR is not writable" on $stderr; the
# test catches the warnings and prints them with the base spelled <base>.
require "tmpdir"
require "fileutils"
require "stringio"

# what Dir.tmpdir falls back to past $TMPDIR: /tmp on Linux, the per-user
# directory on macOS, $TMP or $TEMP where they are set
ENV.delete("TMPDIR")
fallback = Dir.tmpdir
base = File.join(fallback, "sp_tmpdir_usable_#{Process.pid}")
begin
  FileUtils.mkdir_p(File.join(base, "ro"))
  FileUtils.mkdir_p(File.join(base, "w"))
  File.symlink(File.join(base, "w"), File.join(base, "ro", "ln"))
  File.chmod(0o500, File.join(base, "ro"))
  saved_stderr = $stderr
  $stderr = StringIO.new

  ENV["TMPDIR"] = File.join(base, "ro", "ln", "..")
  p Dir.tmpdir == fallback

  # a writable expanded path is still answered
  ENV["TMPDIR"] = File.join(base, "w", "..", "w")
  p Dir.tmpdir == File.join(base, "w")

  # and mktmpdir builds on what tmpdir answered
  ENV["TMPDIR"] = File.join(base, "ro", "ln", "..")
  made = Dir.mktmpdir("probe")
  p made.start_with?(File.join(fallback, "probe"))
  Dir.rmdir(made)
ensure
  if saved_stderr
    print $stderr.string.gsub(base, "<base>")
    $stderr = saved_stderr
  end
  File.chmod(0o700, File.join(base, "ro")) rescue nil
  FileUtils.rm_rf(base)
end

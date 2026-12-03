# Dir.tmpdir tries $TMPDIR, $TMP and $TEMP in that order, as CRuby does,
# and skips a candidate that is not usable: one that does not exist, is
# not a directory, cannot be written, or is world-writable without the
# sticky bit. Dir.mktmpdir builds on the directory it answers. Each
# candidate passed over is reported on $stderr with tmpdir.rb's warning
# (one that cannot be stat'ed is passed over without a word).
#
# Only $TMP and $TEMP used to be ignored, so a program run where only they
# are set (a Windows shell) got the fallback instead of the directory the
# environment named. ENV is read at the call, so each arm sets it first.
#
# The arms print booleans and warnings, not paths, so the output does not depend on
# where the test runs. Every mode change is on a directory this test made,
# and the ensure puts it back and removes it.
require "tmpdir"
require "fileutils"
require "stringio"

# Dir.tmpdir, then the warnings it wrote, with the test's base directory
# spelled <base> so the output does not depend on where the test runs
def tmpdir_warned(base)
  saved = $stderr
  io = StringIO.new
  $stderr = io
  begin
    d = Dir.tmpdir
  ensure
    $stderr = saved
  end
  print io.string.gsub(base, "<base>")
  d
end

base = File.join(Dir.tmpdir, "sp_tmpdir_env_order_#{Process.pid}")
a = File.join(base, "a")
b = File.join(base, "b")
c = File.join(base, "c")
ro = File.join(base, "ro")
ww = File.join(base, "ww")
st = File.join(base, "st")
file = File.join(base, "file")
missing = File.join(base, "missing")

saved = [ENV["TMPDIR"], ENV["TMP"], ENV["TEMP"]]
begin
  [a, b, c, ro, ww, st].each { |d| FileUtils.mkdir_p(d) }
  File.write(file, "x")
  File.chmod(0o500, ro)
  File.chmod(0o777, ww)
  File.chmod(0o1777, st)

  # TMPDIR first
  ENV["TMPDIR"] = a
  ENV["TMP"] = b
  ENV["TEMP"] = c
  p tmpdir_warned(base) == a

  # then TMP
  ENV.delete("TMPDIR")
  p tmpdir_warned(base) == b

  # then TEMP
  ENV.delete("TMP")
  p tmpdir_warned(base) == c

  # an empty value is passed over
  ENV["TMPDIR"] = ""
  ENV["TMP"] = ""
  p tmpdir_warned(base) == c

  # a missing directory, a file and a read-only directory are passed over
  ENV["TMPDIR"] = missing
  ENV["TMP"] = file
  p tmpdir_warned(base) == c
  ENV["TMPDIR"] = ro
  p tmpdir_warned(base) == c

  # world-writable without the sticky bit is passed over, with it is fine
  ENV["TMPDIR"] = ww
  p tmpdir_warned(base) == c
  ENV["TMPDIR"] = st
  p tmpdir_warned(base) == st

  # a relative TEMP is answered expanded, trailing separator and all
  ENV.delete("TMPDIR")
  ENV.delete("TMP")
  # against the working directory, which getcwd answers with symlinks
  # resolved (macOS's /var is /private/var), not against the base's spelling
  Dir.chdir(base) do
    ENV["TEMP"] = "b/../c/"
    p tmpdir_warned(base) == File.join(Dir.pwd, "c")
  end

  # Dir.mktmpdir makes its directory in what Dir.tmpdir answered
  ENV["TMP"] = b
  made = Dir.mktmpdir("probe")
  p File.dirname(made) == b
  p File.basename(made).start_with?("probe")
  Dir.rmdir(made)
  Dir.mktmpdir do |d|
    p File.dirname(d) == b
  end
ensure
  if saved[0] then ENV["TMPDIR"] = saved[0] else ENV.delete("TMPDIR") end
  if saved[1] then ENV["TMP"] = saved[1] else ENV.delete("TMP") end
  if saved[2] then ENV["TEMP"] = saved[2] else ENV.delete("TEMP") end
  File.chmod(0o700, ro) rescue nil
  File.chmod(0o700, ww) rescue nil
  File.chmod(0o700, st) rescue nil
  FileUtils.rm_rf(base)
end
p Dir.exist?(base)

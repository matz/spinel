# File::Stat#readable?, writable? and executable? are about the process, and inspect lists the fields
require "tmpdir"
Dir.mktmpdir do |dir|
  path = File.join(dir, "f")
  File.write(path, "abc")
  root = Process.euid == 0
  [0o000, 0o400, 0o200, 0o100, 0o044, 0o022, 0o011, 0o644, 0o755, 0o077].each do |mode|
    File.chmod(mode, path)
    s = File.stat(path)
    got = [s.readable?, s.writable?, s.executable?]
    real = [s.readable_real?, s.writable_real?, s.executable_real?]
    want = root ? [true, true, mode & 0o111 != 0] : [mode & 0o400 != 0, mode & 0o200 != 0, mode & 0o100 != 0]
    puts "#{mode.to_s(8)} #{got == want} #{real == want} #{got == [File.readable?(path), File.writable?(path), File.executable?(path)]}"
  end
  File.chmod(0o640, path)
  File.utime(Time.at(1_000_000_000), Time.at(1_100_000_000, 5, :nsec), path)
  s = File.stat(path)
  text = s.inspect
  fields = text[/\A#<File::Stat (.*)>\z/, 1].split(", ").to_h { |f| f.split("=", 2) }
  p fields.keys.first(13)
  p fields["mode"], fields["size"], fields["nlink"], fields["uid"] == s.uid.to_s, fields["ino"] == s.ino.to_s
  p fields["dev"] == format("0x%x", s.dev), fields["rdev"] == format("0x%x", s.rdev), fields["blocks"] == s.blocks.to_s
  p fields["atime"] == s.atime.inspect, fields["mtime"] == s.mtime.inspect, fields["ctime"] == s.ctime.inspect
  puts File.lstat(path).inspect[0, 16], File.stat(dir).inspect[/mode=0\d/]
end

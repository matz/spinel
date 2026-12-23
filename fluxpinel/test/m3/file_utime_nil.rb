# File.utime with a nil time.
require "tmpdir"
def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}: #{e.message.sub(/ @ .*| - .*/, "")}"
end
Dir.mktmpdir do |d|
  path = File.join(d, "f")
  File.write(path, "x")
  old = Time.at(0)
  recent = -> { [Time.now - File.atime(path) < 60, Time.now - File.mtime(path) < 60] }
  t(:both_nil) { File.utime(old, old, path); [File.utime(nil, nil, path), recent.call] }
  t(:atime_nil) { File.utime(old, old, path); [File.utime(nil, old, path), recent.call] }
  t(:mtime_nil) { File.utime(old, old, path); [File.utime(old, nil, path), recent.call] }
  t(:lutime_nil) { File.utime(old, old, path); [File.lutime(nil, nil, path), recent.call] }
end

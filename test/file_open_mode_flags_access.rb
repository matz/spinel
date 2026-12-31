require "tmpdir"

path = File.join(Dir.tmpdir, "sp_fdperm_#{Process.pid}.txt")
begin
  File.write(path, "hello")

  File.open(path, "r", flags: File::RDWR) do |f|
    p [:open_read, f.read]
    f.rewind
    f.write("HELLO")
  end
  p [:after_open, File.read(path)]

  f = File.new(path, "r:UTF-8", flags: File::RDWR)
  begin
    p [:new_enc, f.external_encoding.name]
    f.write("world")
    f.rewind
    p [:new_read, f.read]
  ensure
    f.close
  end
ensure
  File.delete(path) if File.exist?(path)
end

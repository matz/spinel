# Errno, FileTest and Warning read as module values, as Math does
[Errno, FileTest, Warning, Math].each do |m|
  p m
  p m.class
  p m.name
end
x = Errno
p x == Errno
p x.equal?(Errno)
p Errno::ENOENT.name
p FileTest.exist?(__FILE__)
class Errno::Mine < Errno::EACCES; end
begin
  raise Errno::Mine, "x"
rescue => e
  p e.class
  p e.message
end

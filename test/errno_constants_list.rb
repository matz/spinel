# Errno's constants are CRuby's errno class names on every platform. A name
# the platform's <errno.h> lacks is Errno::NOERROR (Errno 0), and the same
# class under each name: ECHRNG and EBADE are Linux names, missing on macOS
# and the BSDs.
names = Errno.constants
p names.size
puts names.sort.join(" ")
p Errno.constants(false).size == names.size
p Errno.const_defined?(:ENOENT)
p Errno.const_defined?(:NOERROR)
p Errno.const_defined?(:ECHRNG)
p Errno.const_defined?(:EFOO)
p Errno.const_get(:EACCES)
p Errno.const_get("ENOENT")
p Errno.const_get(:EWOULDBLOCK)
p Errno.const_get(:NOERROR)
p Errno::NOERROR::Errno
p SystemCallError.new("x", 0).class

if RUBY_PLATFORM =~ /darwin|bsd/
  p Errno::ECHRNG
  p Errno::ECHRNG.equal?(Errno::EBADE)
  p Errno.const_get(:ECHRNG)
  e = (raise Errno::ECHRNG rescue $!)
  p e.class
  p e.errno
  caught = begin
    raise Errno::EBADE
  rescue Errno::ECHRNG
    true
  end
  p caught
else
  puts "Errno::NOERROR", "true", "Errno::NOERROR", "Errno::NOERROR", "0", "true"
end

# the builtin modules a program reads by name, through Object.const_get
p Object.const_get(:Errno)
p Object.const_get(:Errno).equal?(Errno)
p Object.const_get(:FileTest)
p Object.const_get(:Warning)
p Object.const_get(:Marshal)
p Object.const_get(:ObjectSpace)
p Object.const_get(:Signal)

# An include of IO::WaitReadable under a condition the run decides, in a
# class below IO::EAGAINWaitReadable, changes nothing: the superclass
# includes the module already, so the include is taken whether it runs or
# not.
class Again < IO::EAGAINWaitReadable
  include IO::WaitReadable if ARGV.empty?
end
class Later < IO::EAGAINWaitWritable
  include IO::WaitWritable unless ARGV.empty?
end
p Again.new.is_a?(IO::WaitReadable), Later.new.is_a?(IO::WaitWritable)
begin
  raise Again
rescue IO::WaitReadable
  puts "rescued"
end

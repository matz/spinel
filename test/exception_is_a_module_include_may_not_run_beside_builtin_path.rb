# An exception class's include that may not run (in a block) beside an
# include of a builtin module by its path: is_a? of the program's module
# answers what the run did.
module App
  module IO
    module WaitReadable; end
  end
  class BuiltinErr < StandardError
    ARGV.each { include IO::WaitReadable }
    include ::IO::WaitReadable
  end
end
e = App::BuiltinErr.new
p e.is_a?(::IO::WaitReadable), e.is_a?(App::IO::WaitReadable)
begin
  raise App::BuiltinErr
rescue App::IO::WaitReadable
  p :program_module
rescue ::IO::WaitReadable
  p :builtin_module
end

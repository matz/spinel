# public_send of a name the run gives on a boxed Kernel, Math, Process, File
# or a module of the program's with module_function: their module functions
# are public singleton methods, whatever the instance side's visibility.
def call(o, m, *a) = o.public_send(m, *a)
p call([Kernel, 1][ARGV.size], [:sprintf, :itself][ARGV.size], "v%s", 1)
p call([Kernel, 1][ARGV.size], [:format, :itself][ARGV.size], "w%d", 2)
p call([Math, 1][ARGV.size], [:sqrt, :itself][ARGV.size], 4.0)
p call([Process, 1][ARGV.size], [:pid, :itself][ARGV.size]).is_a?(Integer)
p call([File, 1][ARGV.size], [:basename, :itself][ARGV.size], "/a/b.rb")
module Mf
  module_function
  def twice(x) = x * 2
end
p call([Mf, 1][ARGV.size], [:twice, :itself][ARGV.size], 3)
p [Kernel, 1][ARGV.size].respond_to?(:sprintf), [Math, 1][ARGV.size].respond_to?(:sqrt)
begin
  call([Object.new, 1][ARGV.size], [:sprintf, :itself][ARGV.size], "x")
rescue NoMethodError => e
  p e.message.start_with?("private method 'sprintf' called")
end

# The program changes its working directory before its first backtrace: the
# source lines and block names of the frames are still read from its own file.
require "tmpdir"

class Runner
  def run
    [1].each do |x|
      raise "boom #{x}"
    end
  end
end

Dir.chdir(Dir.tmpdir)
begin
  Runner.new.run
rescue => e
  puts e.backtrace
end

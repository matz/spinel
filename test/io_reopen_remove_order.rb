# spinel: gc-stress
class IO
  def size = yield 7
end

# One call site must see the current method table on every invocation.
def measure(io)
  p io.size { |n| n } == File.size(__FILE__)
end

f = File.open(__FILE__)
measure(f)
begin
  class File
    remove_method :definitely_missing_xyz, :size
  end
rescue NameError
  p :missing
end
measure(f)

if ARGV.empty?
  begin
    class File
      remove_method :size, :definitely_missing_xyz
    end
  rescue NameError
    p :missing
  end
end
measure(f)
p f.size { |n| n } == 7
f.close

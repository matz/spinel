# #path on a receiver that may be a LoadError, a SyntaxError, an exception of
# the program's with its own #path, or a File.

class DefErr < StandardError
  def path = "dp"
end

p [SyntaxError.new, DefErr.new].map(&:path)
p [LoadError.new, DefErr.new].map { |e| e.path }
p [SyntaxError.new, DefErr.new].map { |e| e.path }
p [LoadError.new, DefErr.new].map(&:path)

f = File.open("/dev/null")
p [f, DefErr.new, LoadError.new].map(&:path)
p [LoadError.new("x"), DefErr.new].map { |e| e.path.class }
f.close

begin
  [ArgumentError.new, DefErr.new].map(&:path)
rescue NoMethodError => e
  puts e.class
end

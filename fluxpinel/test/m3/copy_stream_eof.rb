# IO.copy_stream ends at an EOFError, or a subclass of it, that the
# readpartial or the read of the program raises. Other errors go on.

require "stringio"

class MyEOF < EOFError; end
class DeeperEOF < MyEOF; end

# CRuby copies what the source puts in the String that it passes
class Source
  def initialize(error) = (@error, @n = error, 0)
  def give(buffer)
    raise @error, "x" if (@n += 1) > 2
    buffer.replace("abc")
  end
end
class Part < Source
  def readpartial(length, buffer) = give(buffer)
end
class Read < Source
  def read(length, buffer) = give(buffer)
end

[Part, Read].each do |src|
  [EOFError, MyEOF, DeeperEOF, IOError, KeyError].each do |error|
    out = StringIO.new
    begin
      n = IO.copy_stream(src.new(error), out)
      puts "#{src} #{error}: #{n} #{out.string.inspect}"
    rescue IOError, KeyError => e
      puts "#{src} #{error}: #{e.class} #{out.string.inspect}"
    end
  end
end

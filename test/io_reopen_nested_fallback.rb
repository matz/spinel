# The stream takes the builtin write, but its argument takes File#getbyte.
# A later call on File still sees the override of write.
class File
  def getbyte = 65
  def write(s) = :file
end

f = File.open(__FILE__)
r, w = IO.pipe
p w.write(f.getbyte.chr)
p f.write("ignored")
p w.write(f.getbyte.chr)
w.close
p r.read
r.close
f.close

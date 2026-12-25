# Array() of a File whose class has a to_a of the program's does not read the File.
class File
  def to_a = [:own]
end
v = [File.open(__FILE__), 3]
begin
  Array(v[0])
rescue NotImplementedError
end
p v[0].gets
p Array(v[1])

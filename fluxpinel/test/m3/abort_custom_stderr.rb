# abort calls a $stderr write of one argument once for each part, and another
# write once with the parts
class W
  def write(s) = STDOUT.puts("W #{s.inspect}")
end
class V
  def write(*s) = STDOUT.puts("V #{s.inspect}")
end
class U
  def write(a, b = nil) = STDOUT.puts("U #{[a, b].inspect}")
end
singleton = Object.new
def singleton.write(s) = STDOUT.puts("one #{s.inspect}")

[W.new, V.new, U.new, singleton].each do |o|
  ["bye", "a\0b\n", "a\0b"].each do |m|
    $stderr = o
    begin
      abort m
    rescue SystemExit => e
      $stderr = STDERR
      p e.message
    end
  end
end

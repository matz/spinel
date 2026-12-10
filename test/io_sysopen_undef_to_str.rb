# A subclass that inherits #to_str and then undefines it must raise a runtime
# TypeError in path slots (IO.sysopen, File.exist?) instead of refusing
# compilation.
class Base
  def to_str = "spinel_undef_to_str_path"
end

class P < Base
  undef to_str
end

begin
  IO.sysopen(P.new)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

begin
  File.exist?(P.new)
rescue TypeError => e
  puts "#{e.class}: #{e.message}"
end

# Kernel#putc and IO#putc convert their argument as an Integer of 32 bits
class Two; def to_int = 67; end
class Str; def to_str = "Q"; end
$stdout.sync = true
values = [2**31, 2**31 - 1, -2**31, -2**31 - 1, 2**40, 65.9, 1e10, -1e30, Float::NAN, Float::INFINITY, 321, -190, "", "xyz", nil, :a, [], true, 66r, Two.new, Str.new]
values.each do |v|
  r = begin
    $stdout.putc(v).equal?(v)
  rescue RangeError, TypeError => e
    "#{e.class}: #{e.message}"
  end
  puts " #{r}"
end
r, w = IO.pipe
w.close
[nil, 2**40, 65].each do |v|
  w.putc(v)
rescue IOError, RangeError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
values.each do |v|
  r = begin
    putc(v).equal?(v)
  rescue RangeError, TypeError => e
    "#{e.class}: #{e.message}"
  end
  puts " #{r}"
end
begin
  putc(2**70)
rescue RangeError => e
  puts e.message
end

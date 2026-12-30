require_relative "systypes"
[0, 1, -1, 1000, 2**31 - 1, 2**31, "1"].each do |v|
  begin
    p SysTypes.roundtrip(v)
  rescue RangeError, TypeError => e
    p e.message
  end
end
p SysTypes.offset(2**42), SysTypes.offset(-(2**42))

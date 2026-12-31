require_relative "scankw"
p ScanKw.options(1)
p ScanKw.options(2, {a: 3})
p ScanKw.options(4, {})
h = {b: 5}
p ScanKw.called(h)
p ScanKw.called(1, b: 5)
p ScanKw.clear(h)
p h
begin
  ScanKw.options(h)
rescue ArgumentError => e
  p e.message
end

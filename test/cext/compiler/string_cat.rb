require_relative 'string_cat'
def show(s) = puts("#{s.inspect} #{s.encoding} #{s.bytesize} #{s.valid_encoding?} #{s.ascii_only?}")
def try
  show yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
suffixes = ["", "ab", "\xff\0", "\xff".b, "hé", "a" * 70, "\xc3"]
[nil, "", "x", "\u00e9", "\xff".b, "bin".b].each do |to|
  suffixes.each { |text| try { StringCat.cat(to, text) } }
  try { StringCat.cat_inner(to) }
end
s = +"ab\u00e9"
3.times { StringCat.cat_self(s) }
show s
try { StringCat.cat_self("frozen".freeze) }
try { StringCat.negative }

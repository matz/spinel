begin
  ->(x = (puts :wrong), a:, b:) { x }.call(c: 1)
rescue ArgumentError => error
  p error.message
end

begin
  proc { |x = (puts :wrong), a: 1| x }.call(b: 2)
rescue ArgumentError => error
  p error.message
end

f = ->(pos = (puts :default; 2), key:, **rest) { [pos, key, rest] }
begin
  f.call
rescue ArgumentError => error
  p error.message
end
p f.call(key: nil, extra: 42)
p f.call(3, key: false)

p ->(long_keyword_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_suffix:) {
  long_keyword_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_suffix
}.call(long_keyword_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_abcde_suffix: 123)

wide = ->(param0_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:,
           param1_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:,
           param2_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:,
           param3_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:,
           param4_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:,
           param5_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa:) { 1 }
begin
  wide.call
rescue ArgumentError => error
  p error.message
end
